/* Remaining Main.UpdateWeather arms (Main.cs 51001-51185) and the
 * UpdateTime hooks that still draw on a dedicated server. */

#include "terraria/tick_weather.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tables/npc_sets.h"

#include "world_update_priv.h"

#include <math.h>
#include <string.h>

static float abs_f32(float v)
{
    return v < 0.f ? -v : v;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static tr_ck_value_t *world_field(tr_tick_sim_t *sim, const char *name)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim || !sim->ck || !name) return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

/* Main.NewLightning Main.cs:50979. Lighting/sound are presentation. */
static int new_lightning(tr_tick_sim_t *sim)
{
    if (sim->world.disable_intense_visual_effects)
        return TR_TICK_OK;
    if (sim->world.shimmer_alpha > 0.f)
        return TR_TICK_OK;
    if (tr_rng_next_max(&sim->main_rand, 3, 50982u) == 0)
        sim->world.thunder_delay = tr_rng_next_range(&sim->main_rand, 1, 31, 50983u);
    else if (tr_rng_next_max(&sim->main_rand, 2, 50984u) == 0)
        sim->world.thunder_delay = tr_rng_next_range(&sim->main_rand, 31, 121, 50985u);
    else
        sim->world.thunder_delay = tr_rng_next_range(&sim->main_rand, 11, 61, 50987u);
    sim->world.thunder_distance = sim->world.thunder_delay;
    sim->world.lightning_decay =
        (float)tr_rng_next_double(&sim->main_rand, 50990u) * 0.05f + 0.008f;
    sim->world.lightning_speed =
        (float)tr_rng_next_double(&sim->main_rand, 50991u) * 0.05f + 0.05f;
    return TR_TICK_OK;
}

int tr_tick_weather_on_thunder_zero(tr_tick_sim_t *sim)
{
    int32_t mp;
    float num;
    float cx;
    float cy;
    int32_t num2;
    /* Main.cs:51001. PlaySound is behind Game.IsActive; skip presentation. */
    mp = sim->world.my_player;
    if (mp < 0 || mp >= sim->player_count || mp >= TR_TICK_SIM_PLAYER_CAP)
        mp = 0;
    cx = sim->players[mp].position.x + (float)(sim->players[mp].width / 2);
    cy = sim->players[mp].position.y + (float)(sim->players[mp].height / 2);
    num = (float)sim->world.thunder_distance * 15.f;
    if (tr_rng_next_max(&sim->main_rand, 2, 51004u) == 0)
        num *= -1.f;
    cx += num;
    num2 = tr_f64_to_i32(sim->world.world_surface * 16.0) - 500;
    if (cy > (float)num2)
        cy = (float)num2;
    (void)cx;
    (void)cy;
    return TR_TICK_OK;
}

int tr_tick_weather_lightning_speed(tr_tick_sim_t *sim)
{
    /* Main.cs:51017. Lighting.LightTiles is presentation. */
    sim->world.lightning += sim->world.lightning_speed;
    if (sim->world.lightning >= 1.f) {
        sim->world.lightning = 1.f;
        sim->world.lightning_speed = 0.f;
    }
    return TR_TICK_OK;
}

int tr_tick_weather_lightning_decay(tr_tick_sim_t *sim)
{
    /* Main.cs:51027. Lighting.LightTiles is presentation. */
    sim->world.lightning -= sim->world.lightning_decay;
    return TR_TICK_OK;
}

int tr_tick_weather_storming(tr_tick_sim_t *sim)
{
    float num3 = 600.f;
    float num4 = 1600.f;
    float num5;
    int32_t lo;
    int32_t hi;
    int32_t n5;
    /* Main.cs:51033. */
    if ((double)sim->world.max_raining > 0.8) {
        num3 *= 0.6f;
        num4 *= 0.8f;
    }
    if ((double)sim->world.max_raining > 0.7) {
        num3 *= 0.7f;
        num4 *= 0.9f;
    }
    if ((double)sim->world.max_raining > 0.6) {
        num3 *= 0.8f;
        num4 *= 0.95f;
    }
    if ((double)abs_f32(sim->world.wind_speed_target) > 0.7) {
        num3 *= 0.6f;
        num4 *= 0.8f;
    }
    if ((double)abs_f32(sim->world.wind_speed_target) > 0.6) {
        num3 *= 0.7f;
        num4 *= 0.9f;
    }
    if ((double)abs_f32(sim->world.wind_speed_target) > 0.5) {
        num3 *= 0.8f;
        num4 *= 0.95f;
    }
    lo = tr_f32_to_i32(num3);
    hi = tr_f32_to_i32(num4);
    if (hi <= lo) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "UpdateWeather IsItStorming Next range Main.cs:51066");
    }
    num5 = (float)tr_rng_next_range(&sim->main_rand, lo, hi, 51066u);
    num5 *= (1.f - sim->world.max_raining + 1.f) / 2.f;
    num5 *= (1.f - sim->world.wind_speed_target + 1.f) / 2.f;
    n5 = tr_f32_to_i32(num5);
    if (n5 <= 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "UpdateWeather IsItStorming Next(num5)<=0 Main.cs:51069");
    }
    if (tr_rng_next_max(&sim->main_rand, n5, 51069u) == 0)
        return new_lightning(sim);
    return TR_TICK_OK;
}

int tr_tick_weather_graveyard(tr_tick_sim_t *sim)
{
    int32_t max_value = 120;
    /* Main.cs:51072. */
    if (tr_rng_next_max(&sim->main_rand, max_value, 51074u) == 0)
        return new_lightning(sim);
    return TR_TICK_OK;
}

int tr_tick_weather_reset_wind_extreme(tr_tick_sim_t *sim)
{
    /* Main.ResetWindCounter(true) Main.cs:50971 uses Guid FastRandom.
     * The weather identity pins both counters after that write. */
    sim->world.wind_counter = 0;
    sim->world.extreme_wind_counter = 0;
    if (tr_rng_next_max(&sim->main_rand, 30, 51118u) < 13) {
        if (tr_rng_next_max(&sim->main_rand, 2, 51119u) == 0) {
            sim->world.wind_speed_target = 0.f;
            sim->world.wind_counter =
                tr_rng_next_range(&sim->main_rand, 7200, 28801, 51121u);
        } else {
            sim->world.wind_speed_target =
                (float)tr_rng_next_range(&sim->main_rand, -200, 201, 51124u) * 0.001f;
        }
    } else if (tr_rng_next_max(&sim->main_rand, 20, 51127u) < 13) {
        sim->world.wind_speed_target =
            (float)tr_rng_next_range(&sim->main_rand, -400, 401, 51128u) * 0.001f;
    } else {
        sim->world.wind_speed_target =
            (float)tr_rng_next_range(&sim->main_rand, -850, 851, 51131u) * 0.001f;
    }
    if ((double)abs_f32(sim->world.wind_speed_target) > 0.3)
        sim->world.extreme_wind_counter +=
            tr_rng_next_range(&sim->main_rand, 5, 11, 51135u);
    if ((double)abs_f32(sim->world.wind_speed_target) > 0.5)
        sim->world.extreme_wind_counter +=
            tr_rng_next_range(&sim->main_rand, 10, 21, 51138u);
    if ((double)abs_f32(sim->world.wind_speed_target) > 0.7)
        sim->world.extreme_wind_counter +=
            tr_rng_next_range(&sim->main_rand, 15, 31, 51141u);
    return TR_TICK_OK;
}

int tr_tick_weather_num_clouds_catchup(tr_tick_sim_t *sim)
{
    /* Main.cs:51185. NetMessage is presentation. */
    while ((float)sim->world.num_clouds < 200.f * sim->world.cloud_alpha) {
        sim->world.num_clouds += tr_rng_next_max(&sim->main_rand, 30, 51187u);
        if (sim->world.num_clouds > 200)
            sim->world.num_clouds = 200;
        if (sim->world.num_clouds_temp < sim->world.num_clouds)
            sim->world.num_clouds_temp = sim->world.num_clouds;
    }
    return TR_TICK_OK;
}

int tr_tick_time_unspawn_travel_npc(tr_tick_sim_t *sim)
{
    int32_t num = -1;
    int32_t i;
    int32_t n;
    int32_t num2;
    int32_t num3;
    int32_t sw;
    int32_t sh;
    int32_t srx;
    int32_t sry;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int flag = 1;
    /* WorldGen.UnspawnTravelNPC WorldGen.cs:1403. NewText is presentation. */
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == 368) {
            num = i;
            break;
        }
    }
    if (num < 0)
        return TR_TICK_OK;
    num2 = tr_f32_to_i32((sim->npcs[num].position.x
                          + (float)(sim->npcs[num].width / 2)) / 16.f);
    num3 = tr_f32_to_i32((sim->npcs[num].position.y
                          + (float)(sim->npcs[num].height / 2)) / 16.f);
    sw = sim->world.npc_s_width;
    sh = sim->world.npc_s_height;
    srx = sim->world.npc_safe_range_x;
    sry = sim->world.npc_safe_range_y;
    rx = num2 * 16 + 8 - sw / 2 - srx;
    ry = num3 * 16 + 8 - sh / 2 - sry;
    rw = sw + srx * 2;
    rh = sh + sry * 2;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n; i++) {
        int32_t px;
        int32_t py;
        if (!sim->players[i].active) continue;
        px = tr_f32_to_i32(sim->players[i].position.x);
        py = tr_f32_to_i32(sim->players[i].position.y);
        if (rect_intersects(px, py, sim->players[i].width, sim->players[i].height,
                            rx, ry, rw, rh)) {
            flag = 0;
            break;
        }
    }
    if (flag) {
        sim->npcs[num].active = 0;
        sim->npcs[num].net_skip = -1;
        sim->npcs[num].life = 0;
    }
    return TR_TICK_OK;
}

static int32_t roll_luck(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                         int32_t range, uint32_t site)
{
    /* Player.RollLuck Player.cs:15501. NextFloat is (float)NextDouble. */
    if (p->luck > 0.f
        && (float)tr_rng_next_double(&sim->main_rand, site) < p->luck) {
        int32_t inner = tr_rng_next_range(&sim->main_rand, range / 2, range, site);
        return tr_rng_next_max(&sim->main_rand, inner, site);
    }
    if (p->luck < 0.f
        && (float)tr_rng_next_double(&sim->main_rand, site) < 0.f - p->luck) {
        int32_t inner = tr_rng_next_range(&sim->main_rand, range, range * 2, site);
        return tr_rng_next_max(&sim->main_rand, inner, site);
    }
    return tr_rng_next_max(&sim->main_rand, range, site);
}

static int shop_can_add(const int32_t *shop, int32_t it)
{
    int32_t i;
    /* Chest.SetupTravelShop_CanAddItemToShop Chest.cs:1078. */
    if (it == 0)
        return 0;
    for (i = 0; i < 40; i++) {
        if (shop[i] == it)
            return 0;
        if (it == 3637) {
            int32_t num = shop[i];
            if ((uint32_t)(num - 3621) <= 1u || (uint32_t)(num - 3633) <= 9u)
                return 0;
        }
    }
    return 1;
}

static int shop_add(tr_tick_sim_t *sim, int32_t *shop, int32_t it,
                    int32_t *added, int32_t *count)
{
    /* Chest.SetupTravelShop_AddToShop Chest.cs:999. */
    if (it == 0)
        return TR_TICK_OK;
    (*added)++;
    if (*count < 0 || *count >= 40)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "travelShop overflow Chest.cs:1005");
    shop[*count] = it;
    (*count)++;
    if (it == 2260) {
        if (*count + 1 >= 40)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "travelShop overflow Chest.cs:1008");
        shop[(*count)++] = 2261;
        shop[(*count)++] = 2262;
    }
    if (it == 4555) {
        if (*count + 1 >= 40)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "travelShop overflow Chest.cs:1015");
        shop[(*count)++] = 4556;
        shop[(*count)++] = 4557;
    }
    if (it == 4321) {
        if (*count >= 40)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "travelShop overflow Chest.cs:1022");
        shop[(*count)++] = 4322;
    }
    if (it == 4323) {
        if (*count + 1 >= 40)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "travelShop overflow Chest.cs:1026");
        shop[(*count)++] = 4324;
        shop[(*count)++] = 4365;
    }
    if (it == 5390) {
        if (*count + 1 >= 40)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "travelShop overflow Chest.cs:1034");
        shop[(*count)++] = 5386;
        shop[(*count)++] = 5387;
    }
    if (it == 4666) {
        if (*count + 1 >= 40)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "travelShop overflow Chest.cs:1041");
        shop[(*count)++] = 4664;
        shop[(*count)++] = 4665;
    }
    if (it == 3637) {
        int32_t roll;
        (*count)--;
        roll = tr_rng_next_max(&sim->main_rand, 6, 1049u);
        if (*count + 1 >= 40)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "travelShop overflow Chest.cs:1049");
        switch (roll) {
        case 0:
            shop[(*count)++] = 3637;
            shop[(*count)++] = 3642;
            break;
        case 1:
            shop[(*count)++] = 3621;
            shop[(*count)++] = 3622;
            break;
        case 2:
            shop[(*count)++] = 3634;
            shop[(*count)++] = 3639;
            break;
        case 3:
            shop[(*count)++] = 3633;
            shop[(*count)++] = 3638;
            break;
        case 4:
            shop[(*count)++] = 3635;
            shop[(*count)++] = 3640;
            break;
        default:
            shop[(*count)++] = 3636;
            shop[(*count)++] = 3641;
            break;
        }
    }
    return TR_TICK_OK;
}

static void shop_adjust_rarity(int32_t attempts, int32_t *rarity)
{
    /* Chest.SetupTravelShop_AdjustSlotRarities Chest.cs:1183. */
    if (rarity[5] > 1 && attempts > 4700) rarity[5] = 1;
    if (rarity[4] > 1 && attempts > 4600) rarity[4] = 1;
    if (rarity[3] > 1 && attempts > 4500) rarity[3] = 1;
    if (rarity[2] > 1 && attempts > 4400) rarity[2] = 1;
    if (rarity[1] > 1 && attempts > 4300) rarity[1] = 1;
    if (rarity[0] > 1 && attempts > 4200) rarity[0] = 1;
}

static void shop_get_item(tr_tick_sim_t *sim, const tr_tick_player_t *player,
                          const int32_t *rarity, int32_t *it, int32_t min_rarity)
{
    /* Chest.SetupTravelShop_GetItem Chest.cs 1204-1418 */
    if (min_rarity <= 4 && roll_luck(sim, player, rarity[4], 1206u) == 0)
        *it = 3309;
    if (min_rarity <= 3 && roll_luck(sim, player, rarity[3], 1209u) == 0)
        *it = 3314;
    if (roll_luck(sim, player, rarity[5], 1212u) == 0)
        *it = 1987;
    if (min_rarity > 4)
        return;
    if (roll_luck(sim, player, rarity[4], 1218u) == 0 && sim->world.hard_mode)
        *it = 2270;
    if (roll_luck(sim, player, rarity[4], 1221u) == 0 && sim->world.hard_mode)
        *it = 4760;
    if (roll_luck(sim, player, rarity[4], 1224u) == 0)
        *it = 2278;
    if (roll_luck(sim, player, rarity[4], 1227u) == 0)
        *it = 2271;
    if (min_rarity > 3)
        return;
    if (roll_luck(sim, player, rarity[3], 1233u) == 0 && sim->world.hard_mode
        && sim->world.npc_downed_mech_boss1 && sim->world.npc_downed_mech_boss2
        && sim->world.npc_downed_mech_boss3)
        *it = 2223;
    if (roll_luck(sim, player, rarity[3], 1236u) == 0)
        *it = 2272;
    if (roll_luck(sim, player, rarity[3], 1239u) == 0)
        *it = 2276;
    if (roll_luck(sim, player, rarity[3], 1242u) == 0)
        *it = 2284;
    if (roll_luck(sim, player, rarity[3], 1245u) == 0)
        *it = 2285;
    if (roll_luck(sim, player, rarity[3], 1248u) == 0)
        *it = 2286;
    if (roll_luck(sim, player, rarity[3], 1251u) == 0)
        *it = 2287;
    if (roll_luck(sim, player, rarity[3], 1254u) == 0)
        *it = 4744;
    if (roll_luck(sim, player, rarity[3], 1257u) == 0 && sim->world.npc_downed_boss3)
        *it = 2296;
    if (roll_luck(sim, player, rarity[3], 1260u) == 0)
        *it = 3628;
    if (roll_luck(sim, player, rarity[3], 1263u) == 0 && sim->world.hard_mode)
        *it = 4091;
    if (roll_luck(sim, player, rarity[3], 1266u) == 0)
        *it = 4603;
    if (roll_luck(sim, player, rarity[3], 1269u) == 0)
        *it = 4604;
    if (roll_luck(sim, player, rarity[3], 1272u) == 0)
        *it = 5297;
    if (roll_luck(sim, player, rarity[3], 1275u) == 0)
        *it = 4605;
    if (roll_luck(sim, player, rarity[3], 1278u) == 0)
        *it = 4550;
    if (min_rarity > 2)
        return;
    if (roll_luck(sim, player, rarity[2], 1284u) == 0)
        *it = 2268;
    if (roll_luck(sim, player, rarity[2], 1287u) == 0
        && sim->world.world_gen_shadow_orb_smashed)
        *it = 2269;
    if (roll_luck(sim, player, rarity[2], 1290u) == 0)
        *it = 1988;
    if (roll_luck(sim, player, rarity[2], 1293u) == 0)
        *it = 2275;
    if (roll_luck(sim, player, rarity[2], 1296u) == 0)
        *it = 2279;
    if (roll_luck(sim, player, rarity[2], 1299u) == 0)
        *it = 2277;
    if (roll_luck(sim, player, rarity[2], 1302u) == 0)
        *it = 4555;
    if (roll_luck(sim, player, rarity[2], 1305u) == 0)
        *it = 4321;
    if (roll_luck(sim, player, rarity[2], 1308u) == 0)
        *it = 4323;
    if (roll_luck(sim, player, rarity[2], 1311u) == 0)
        *it = 5390;
    if (roll_luck(sim, player, rarity[2], 1314u) == 0)
        *it = 4549;
    if (roll_luck(sim, player, rarity[2], 1317u) == 0)
        *it = 4561;
    if (roll_luck(sim, player, rarity[2], 1320u) == 0)
        *it = 4774;
    if (roll_luck(sim, player, rarity[2], 1323u) == 0)
        *it = 5136;
    if (roll_luck(sim, player, rarity[2], 1326u) == 0)
        *it = 5305;
    if (roll_luck(sim, player, rarity[2], 1329u) == 0)
        *it = 4562;
    if (roll_luck(sim, player, rarity[2], 1332u) == 0)
        *it = 4558;
    if (roll_luck(sim, player, rarity[2], 1335u) == 0)
        *it = 4559;
    if (roll_luck(sim, player, rarity[2], 1338u) == 0)
        *it = 4563;
    if (roll_luck(sim, player, rarity[2], 1341u) == 0)
        *it = 4666;
    if (roll_luck(sim, player, rarity[2], 1344u) == 0
        && (sim->world.npc_downed_boss1 || sim->world.npc_downed_boss2
            || sim->world.npc_downed_boss3 || sim->world.npc_downed_queen_bee
            || sim->world.hard_mode)) {
        *it = 4347;
        if (sim->world.hard_mode)
            *it = 4348;
    }
    if (roll_luck(sim, player, rarity[2], 1350u) == 0 && sim->world.npc_downed_boss1)
        *it = 3262;
    if (roll_luck(sim, player, rarity[2], 1353u) == 0
        && sim->world.npc_downed_mech_boss_any)
        *it = 3284;
    if (min_rarity > 1)
        return;
    if (roll_luck(sim, player, rarity[1], 1359u) == 0)
        *it = 2267;
    if (roll_luck(sim, player, rarity[1], 1362u) == 0)
        *it = 2214;
    if (roll_luck(sim, player, rarity[1], 1365u) == 0)
        *it = 2215;
    if (roll_luck(sim, player, rarity[1], 1368u) == 0)
        *it = 2216;
    if (roll_luck(sim, player, rarity[1], 1371u) == 0)
        *it = 2217;
    if (roll_luck(sim, player, rarity[1], 1374u) == 0)
        *it = 3624;
    if (roll_luck(sim, player, rarity[1], 1377u) == 0) {
        if (sim->world.remix_world)
            *it = 671;
        else
            *it = 2273;
    }
    if (roll_luck(sim, player, rarity[1], 1384u) == 0)
        *it = 2274;
    if (min_rarity > 0)
        return;
    if (roll_luck(sim, player, rarity[0], 1388u) == 0)
        *it = 2266;
    if (roll_luck(sim, player, rarity[0], 1391u) == 0)
        *it = 2281 + tr_rng_next_max(&sim->main_rand, 3, 1392u);
    if (roll_luck(sim, player, rarity[0], 1394u) == 0)
        *it = 2258;
    if (roll_luck(sim, player, rarity[0], 1397u) == 0)
        *it = 2242;
    if (roll_luck(sim, player, rarity[0], 1400u) == 0)
        *it = 2260;
    if (roll_luck(sim, player, rarity[0], 1403u) == 0)
        *it = 3637;
    if (roll_luck(sim, player, rarity[0], 1406u) == 0)
        *it = 4420;
    if (roll_luck(sim, player, rarity[0], 1409u) == 0)
        *it = 3119;
    if (roll_luck(sim, player, rarity[0], 1412u) == 0)
        *it = 3118;
    if (roll_luck(sim, player, rarity[0], 1415u) == 0)
        *it = 3099;
}

static void shop_get_painting(tr_tick_sim_t *sim, const tr_tick_player_t *player,
                              const int32_t *rarity, int32_t *it, int32_t min_rarity)
{
    /* Chest.SetupTravelShop_GetPainting Chest.cs:1097. */
    if (roll_luck(sim, player, rarity[3], 1099u) == 0 && !sim->world.dont_starve_world)
        *it = 5121;
    if (roll_luck(sim, player, rarity[3], 1102u) == 0 && !sim->world.dont_starve_world)
        *it = 5122;
    if (roll_luck(sim, player, rarity[3], 1105u) == 0 && !sim->world.dont_starve_world)
        *it = 5124;
    if (roll_luck(sim, player, rarity[3], 1108u) == 0 && !sim->world.dont_starve_world)
        *it = 5123;
    if (min_rarity > 2)
        return;
    if (roll_luck(sim, player, rarity[2], 1114u) == 0 && sim->world.hard_mode
        && sim->world.npc_downed_moonlord)
        *it = 3596;
    if (roll_luck(sim, player, rarity[2], 1117u) == 0 && sim->world.hard_mode
        && sim->world.npc_downed_martians)
        *it = 2865;
    if (roll_luck(sim, player, rarity[2], 1120u) == 0 && sim->world.hard_mode
        && sim->world.npc_downed_martians)
        *it = 2866;
    if (roll_luck(sim, player, rarity[2], 1123u) == 0 && sim->world.hard_mode
        && sim->world.npc_downed_martians)
        *it = 2867;
    if (roll_luck(sim, player, rarity[2], 1126u) == 0 && sim->world.npc_downed_frost)
        *it = 3055;
    if (roll_luck(sim, player, rarity[2], 1129u) == 0 && sim->world.npc_downed_frost)
        *it = 3056;
    if (roll_luck(sim, player, rarity[2], 1132u) == 0 && sim->world.npc_downed_frost)
        *it = 3057;
    if (roll_luck(sim, player, rarity[2], 1135u) == 0 && sim->world.npc_downed_frost)
        *it = 3058;
    if (roll_luck(sim, player, rarity[2], 1138u) == 0 && sim->world.npc_downed_frost)
        *it = 3059;
    if (roll_luck(sim, player, rarity[2], 1141u) == 0 && sim->world.hard_mode
        && sim->world.npc_downed_moonlord)
        *it = 5243;
    if (min_rarity > 1)
        return;
    if (roll_luck(sim, player, rarity[1], 1145u) == 0 && sim->world.dont_starve_world)
        *it = 5121;
    if (roll_luck(sim, player, rarity[1], 1148u) == 0 && sim->world.dont_starve_world)
        *it = 5122;
    if (roll_luck(sim, player, rarity[1], 1151u) == 0 && sim->world.dont_starve_world)
        *it = 5124;
    if (roll_luck(sim, player, rarity[1], 1154u) == 0 && sim->world.dont_starve_world)
        *it = 5123;
    if (roll_luck(sim, player, rarity[1], 1157u) == 0)
        *it = 5225;
    if (roll_luck(sim, player, rarity[1], 1160u) == 0)
        *it = 5229;
    if (roll_luck(sim, player, rarity[1], 1163u) == 0)
        *it = 5232;
    if (roll_luck(sim, player, rarity[1], 1166u) == 0)
        *it = 5389;
    if (roll_luck(sim, player, rarity[1], 1169u) == 0)
        *it = 5233;
    if (roll_luck(sim, player, rarity[1], 1172u) == 0)
        *it = 5241;
    if (roll_luck(sim, player, rarity[1], 1175u) == 0)
        *it = 5244;
    if (roll_luck(sim, player, rarity[1], 1178u) == 0)
        *it = 5242;
}

static int setup_travel_shop(tr_tick_sim_t *sim)
{
    int32_t shop[40];
    const tr_tick_player_t *player = NULL;
    tr_tick_player_t dummy;
    int32_t i;
    int32_t n;
    int32_t num;
    int32_t count = 0;
    int32_t added = 0;
    int32_t rarity[6];
    int32_t num2;
    int32_t it;
    int rc;
    /* Chest.SetupTravelShop Chest.cs:1423. Main.travelShop is outside the
     * tick schema; tick_tape compares sim->travel_shop with the oracle's
     * aux.jsonl hash. NPCLoader hook is empty. */
    memset(shop, 0, sizeof(shop));
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n; i++) {
        if (!sim->players[i].active) continue;
        if (player == NULL || player->luck < sim->players[i].luck)
            player = &sim->players[i];
    }
    if (player == NULL) {
        memset(&dummy, 0, sizeof(dummy));
        player = &dummy;
    }
    num = tr_rng_next_range(&sim->main_rand, 4, 7, 1439u);
    if (roll_luck(sim, player, 4, 1440u) == 0)
        num++;
    if (roll_luck(sim, player, 8, 1443u) == 0)
        num++;
    if (roll_luck(sim, player, 16, 1446u) == 0)
        num++;
    if (roll_luck(sim, player, 32, 1449u) == 0)
        num++;
    if (sim->world.get_good_world && roll_luck(sim, player, 2, 1452u) == 0)
        num++;
    if (sim->world.npc_peddlers_satchel_was_used)
        num++;
    if (sim->world.tenth_anniversary_world) {
        if (!sim->world.get_good_world)
            num++;
        num++;
    }
    rarity[0] = 100;
    rarity[1] = 200;
    rarity[2] = 300;
    rarity[3] = 400;
    rarity[4] = 500;
    rarity[5] = 600;
    num2 = 0;
    if (sim->world.hard_mode) {
        it = 0;
        while (num2 < 5000) {
            num2++;
            shop_adjust_rarity(num2, rarity);
            shop_get_item(sim, player, rarity, &it, 2);
            if (shop_can_add(shop, it)) {
                rc = shop_add(sim, shop, it, &added, &count);
                if (rc != TR_TICK_OK) return rc;
                break;
            }
        }
    }
    while (added < num) {
        int32_t it2 = 0;
        shop_get_item(sim, player, rarity, &it2, 0);
        if (shop_can_add(shop, it2)) {
            rc = shop_add(sim, shop, it2, &added, &count);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    num2 = 0;
    it = 0;
    while (num2 < 5000) {
        num2++;
        shop_adjust_rarity(num2, rarity);
        shop_get_painting(sim, player, rarity, &it, 0);
        if (shop_can_add(shop, it)) {
            rc = shop_add(sim, shop, it, &added, &count);
            if (rc != TR_TICK_OK) return rc;
            break;
        }
    }
    /* Chest.cs 1424-1426 clears Main.travelShop, then fills it. */
    memcpy(sim->travel_shop, shop, sizeof(sim->travel_shop));
    sim->travel_shop_set = 1;
    return TR_TICK_OK;
}

static int tile_solid_or_platform(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    uint16_t t;
    if (!wu_in_array(w, x, y))
        return 1;
    if (wu_solid_tile(sim, x, y))
        return 1;
    if (!wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    return wu_solid_top(sim, t) ? 1 : 0;
}

static int air_or_nonsolid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    uint16_t t;
    if (!wu_in_array(w, x, y))
        return 0;
    if (!wu_active(w, x, y))
        return 1;
    t = wu_type(w, x, y);
    if (!wu_solid(sim, t) || wu_solid_top(sim, t))
        return 1;
    return 0;
}

static int player_near_rect(const tr_tick_sim_t *sim, int32_t rx, int32_t ry,
                            int32_t rw, int32_t rh)
{
    int32_t i;
    int32_t n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n; i++) {
        int32_t px;
        int32_t py;
        if (!sim->players[i].active) continue;
        px = tr_f32_to_i32(sim->players[i].position.x);
        py = tr_f32_to_i32(sim->players[i].position.y);
        if (rect_intersects(px, py, sim->players[i].width, sim->players[i].height,
                            rx, ry, rw, rh))
            return 1;
    }
    return 0;
}

int tr_tick_time_spawn_travel_npc(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    int32_t array[200];
    int32_t num2 = 0;
    int32_t num;
    int32_t min_value;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t k;
    int32_t l;
    int32_t num7;
    int32_t num8;
    int flag = 0;
    int32_t slot;
    int rc;
    int32_t sw;
    int32_t sh;
    int32_t srx;
    int32_t sry;
    tr_collision_query_t cq;
    /* WorldGen.SpawnTravelNPC WorldGen.cs:1441. */
    if (sim->world.eclipse || !sim->world.day_time
        || (sim->world.invasion_type > 0 && sim->world.invasion_delay == 0
            && sim->world.invasion_size > 0))
        return TR_TICK_OK;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == 368)
            return TR_TICK_OK;
    }
    rc = setup_travel_shop(sim);
    if (rc != TR_TICK_OK) return rc;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].town_npc
            && sim->npcs[i].type != 37 && !sim->npcs[i].homeless) {
            array[num2] = i;
            num2++;
        }
    }
    if (num2 == 0)
        return TR_TICK_OK;
    num = array[tr_rng_next_max(&sim->main_rand, num2, 1466u)];
    sim->world.world_gen_best_x = sim->npcs[num].home_tile_x;
    sim->world.world_gen_best_y = sim->npcs[num].home_tile_y;
    min_value = sim->world.world_gen_best_x;
    num3 = sim->world.world_gen_best_x;
    num4 = sim->world.world_gen_best_y;
    num5 = sim->world.world_gen_best_x;
    while (num5 > sim->world.world_gen_best_x - 10
           && tile_solid_or_platform(sim, num5, num4)
           && air_or_nonsolid(sim, num5, num4 - 1)
           && air_or_nonsolid(sim, num5, num4 - 2)
           && air_or_nonsolid(sim, num5, num4 - 3)) {
        min_value = num5;
        num5--;
    }
    for (k = sim->world.world_gen_best_x;
         k < sim->world.world_gen_best_x + 10
         && tile_solid_or_platform(sim, k, num4)
         && air_or_nonsolid(sim, k, num4 - 1)
         && air_or_nonsolid(sim, k, num4 - 2)
         && air_or_nonsolid(sim, k, num4 - 3);
         k++) {
        num3 = k;
    }
    for (l = 0; l < 30; l++) {
        int32_t num6;
        if (num3 + 1 <= min_value)
            break;
        num6 = tr_rng_next_range(&sim->main_rand, min_value, num3 + 1, 1483u);
        if (l < 20) {
            if (num6 < sim->world.world_gen_best_x - 1
                || num6 > sim->world.world_gen_best_x + 1) {
                sim->world.world_gen_best_x = num6;
                break;
            }
        } else if (num6 != sim->world.world_gen_best_x) {
            sim->world.world_gen_best_x = num6;
            break;
        }
    }
    num7 = sim->world.world_gen_best_x;
    num8 = sim->world.world_gen_best_y;
    tr_collision_query_init(&cq, wu_w(sim));
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    sw = sim->world.npc_s_width;
    sh = sim->world.npc_s_height;
    srx = sim->world.npc_safe_range_x;
    sry = sim->world.npc_safe_range_y;
    if (!flag && !((double)num8 > sim->world.world_surface)) {
        int32_t m;
        for (m = 20; m < 500; m++) {
            int32_t nn;
            for (nn = 0; nn < 2; nn++) {
                num7 = (nn != 0)
                    ? (sim->world.world_gen_best_x - m * 2)
                    : (sim->world.world_gen_best_x + m * 2);
                if (num7 > 10 && num7 < sim->world.max_tiles_x - 10) {
                    int32_t num9 = sim->world.world_gen_best_y - m;
                    double num10 = (double)(sim->world.world_gen_best_y + m);
                    int32_t num11;
                    if (num9 < 10)
                        num9 = 10;
                    if (num10 > sim->world.world_surface)
                        num10 = sim->world.world_surface;
                    for (num11 = num9; (double)num11 < num10; num11++) {
                        const tr_world_t *w = wu_wc(sim);
                        int solid_hit = 0;
                        int cqrc;
                        num8 = num11;
                        if (!wu_in_array(w, num7, num8))
                            continue;
                        if (!wu_nactive(w, num7, num8)
                            || !wu_solid(sim, wu_type(w, num7, num8)))
                            continue;
                        if ((wu_in_array(w, num7, num8 - 3) && wu_liq(w, num7, num8 - 3) != 0)
                            || (wu_in_array(w, num7, num8 - 2) && wu_liq(w, num7, num8 - 2) != 0)
                            || (wu_in_array(w, num7, num8 - 1) && wu_liq(w, num7, num8 - 1) != 0))
                            break;
                        cqrc = tr_collision_solid_tiles(&cq, num7 - 1, num7 + 1,
                                                        num8 - 3, num8 - 1,
                                                        &solid_hit);
                        if (cqrc != TR_CQ_OK)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                    "SpawnTravelNPC SolidTiles WorldGen.cs:1517");
                        if (solid_hit)
                            break;
                        flag = 1;
                        {
                            int32_t rx = num7 * 16 + 8 - sw / 2 - srx;
                            int32_t ry = num8 * 16 + 8 - sh / 2 - sry;
                            int32_t rw = sw + srx * 2;
                            int32_t rh = sh + sry * 2;
                            if (player_near_rect(sim, rx, ry, rw, rh))
                                flag = 0;
                        }
                        break;
                    }
                }
                if (flag)
                    break;
            }
            if (flag)
                break;
        }
    }
    rc = tr_npc_new(sim, num7 * 16, num8 * 16, 368, 1,
                    0.f, 0.f, 0.f, 0.f, 255, &slot);
    if (rc != TR_TICK_OK) return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
        return TR_TICK_OK;
    sim->npcs[slot].home_tile_x = sim->world.world_gen_best_x;
    sim->npcs[slot].home_tile_y = sim->world.world_gen_best_y;
    sim->npcs[slot].homeless = 1;
    if (num7 < sim->world.world_gen_best_x)
        sim->npcs[slot].direction = 1;
    else if (num7 > sim->world.world_gen_best_x)
        sim->npcs[slot].direction = -1;
    sim->npcs[slot].net_update = 1;
    return TR_TICK_OK;
}

static int32_t type_to_default_head(int32_t type)
{
    /* NPC.TypeToDefaultHeadIndex NPC.cs:1731. No-mod default is 0. */
    switch (type) {
    case 17: return 2;
    case 18: return 3;
    case 19: return 6;
    case 20: return 5;
    case 22: return 1;
    case 38: return 4;
    case 54: return 7;
    case 107: return 9;
    case 108: return 10;
    case 124: return 8;
    case 142: return 11;
    case 160: return 12;
    case 178: return 13;
    case 207: return 14;
    case 208: return 15;
    case 209: return 16;
    case 227: return 17;
    case 228: return 18;
    case 229: return 19;
    case 353: return 20;
    case 368: return 21;
    case 369: return 22;
    case 441: return 23;
    case 550: return 24;
    case 588: return 25;
    case 633: return 26;
    case 663: return 45;
    case 637: return 27;
    case 638: return 33;
    case 656: return 39;
    case 670: return 46;
    case 678: return 47;
    case 679: return 48;
    case 680: return 49;
    case 681: return 50;
    case 682: return 51;
    case 683: return 52;
    case 684: return 53;
    default: return 0;
    }
}

static int collect_taxes(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t num = 50;
    int32_t num2 = 250000;
    int32_t num3 = 0;
    int32_t i;
    int32_t n;
    /* Player.CollectTaxes Player.cs:20107. buyPrice(0,0,0,50)=50,
     * buyPrice(0,25)=250000. */
    if (sim->world.tenth_anniversary_world) {
        num2 *= 2;
        num *= 2;
    }
    if (!sim->world.npc_tax_collector || p->tax_money >= num2)
        return TR_TICK_OK;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        int32_t type = sim->npcs[i].type;
        if (!sim->npcs[i].active) continue;
        if (sim->npcs[i].homeless) continue;
        if (type >= 0 && type < 688 && tr_npc_sets_is_town_pet(type))
            continue;
        if (type_to_default_head(type) > 0)
            num3++;
    }
    p->tax_money += num * num3;
    if (p->tax_money > num2)
        p->tax_money = num2;
    return TR_TICK_OK;
}

int tr_tick_time_tax_collector(tr_tick_sim_t *sim)
{
    int32_t mp;
    tr_tick_player_t *p;
    /* Main.cs:56393. */
    mp = sim->world.my_player;
    if (mp < 0 || mp >= sim->player_count || mp >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "taxCollector myPlayer Main.cs:56394");
    p = &sim->players[mp];
    p->tax_timer += sim->world.day_rate;
    if (p->tax_timer >= sim->world.player_tax_rate) {
        p->tax_timer -= sim->world.player_tax_rate;
        return collect_taxes(sim, p);
    }
    return TR_TICK_OK;
}

static int can_npc_party(const tr_tick_sim_t *sim, int32_t slot)
{
    int32_t type;
    const tr_tick_npc_t *n;
    /* BirthdayParty.CanNPCParty BirthdayParty.cs:51. */
    if (slot < 0 || slot >= sim->npc_count || slot >= TR_TICK_SIM_NPC_CAP)
        return 0;
    n = &sim->npcs[slot];
    if (!n->active || !n->town_npc || n->ai_style == 0)
        return 0;
    type = n->type;
    if (type == 37 || type == 453 || type == 441)
        return 0;
    if (type >= 0 && type < 688 && tr_npc_sets_is_town_pet(type))
        return 0;
    return 1;
}

int tr_tick_time_birthday_celebrating_prune(tr_tick_sim_t *sim)
{
    tr_ck_value_t *list;
    int32_t i;
    /* BirthdayParty.UpdateTime BirthdayParty.cs:160. BroadcastText is
     * presentation. Sky activate is skipped under netMode != 2 only on
     * the presentation side; the prune is simulation. */
    list = world_field(sim, "Terraria.GameContent.Events.BirthdayParty.CelebratingNPCs");
    if (!list || (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "BirthdayParty.CelebratingNPCs missing BirthdayParty.cs:161");
    }
    i = 0;
    while (i < list->n) {
        int32_t slot;
        if (!list->u.seq.items) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "CelebratingNPCs items missing BirthdayParty.cs:162");
        }
        if (list->u.seq.items[i].kind != TR_CK_KIND_I32) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "CelebratingNPCs element kind BirthdayParty.cs:162");
        }
        slot = list->u.seq.items[i].u.i32;
        if (!can_npc_party(sim, slot)) {
            int32_t rest = list->n - i - 1;
            if (rest > 0)
                memmove(&list->u.seq.items[i], &list->u.seq.items[i + 1],
                        (size_t)rest * sizeof(list->u.seq.items[0]));
            list->n--;
            sim->world.birthday_party_celebrating_npcs = list->n;
            continue;
        }
        i++;
    }
    sim->world.birthday_party_celebrating_npcs = list->n;
    if (list->n == 0) {
        sim->world.birthday_party_genuine_party = 0;
    }
    return TR_TICK_OK;
}
