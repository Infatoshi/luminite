/* Client-faithful full mode, port side (oracle strip 0083,
 * LuminiteClientFrame.cs). See include/terraria/client_frame.h. */

#include "terraria/npc/npc_ai.h"
#include "terraria/client_frame.h"

#include "terraria/fast_random.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_profile.h"
#include "terraria/tick_sim.h"
#include "terraria/world/dust_update.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

/* C# float helpers ------------------------------------------------------ */

static int32_t sign_f32(float v)
{
    if (v > 0.f)
        return 1;
    if (v < 0.f)
        return -1;
    return 0;
}

static float clamp_f32(float v, float lo, float hi)
{
    /* MathHelper.Clamp: v > hi ? hi : v; v < lo ? lo : v. */
    v = v > hi ? hi : v;
    v = v < lo ? lo : v;
    return v;
}

/* (int)MathHelper.Clamp((float)Math.Floor(Math.Abs(WindForVisuals) * 10f)
 * [* (float)Math.Sign(WindForVisuals)], -5f, 5f): Main.cs 16411, 16418,
 * 16432. */
static int32_t wind_step(float wind, int signed_step)
{
    float f = (float)floor((double)(fabsf(wind) * 10.0f));
    if (signed_step)
        f = f * (float)sign_f32(wind);
    return tr_f32_to_i32(clamp_f32(f, -5.f, 5.f));
}

static float vec_len(float x, float y)
{
    /* Vector2.Length: (float)Math.Sqrt(X * X + Y * Y) with float products. */
    float s = x * x + y * y;
    return (float)sqrt((double)s);
}

static int32_t floor_div16(float v)
{
    /* (int)Math.Floor(v / 16f) */
    return tr_f64_to_i32(floor((double)(v / 16.0f)));
}

/* Tile, wall and item icon animation (Main.cs:14756-14758), on the
 * animation stream (LuminiteClientFrame.Anim). DoUpdate_AnimateItemIcons
 * only advances DrawAnimation objects, which are outside the schema. */

/* Main.AnimateTiles_WeatherVane Main.cs 16434-16453. */
static void animate_weather_vane(tr_tick_world_t *w, tr_rng_stream_t *anim)
{
    int32_t num = sign_f32(w->wind_speed_current);
    int32_t num2 = wind_step(w->wind_speed_current, 0);
    int32_t num3 = 6;
    w->tile_frame_counter[490] += num2;
    if (w->tile_frame_counter[490] < num3)
        return;

    w->tile_frame_counter[490] -= num3 * w->tile_frame_counter[490];
    if ((w->tile_frame[490] != 0 || num != -1) && (w->tile_frame[490] != 6 || num != 1)) {
        if (++w->tile_frame[490] >= 12) {
            w->tile_frame[490] = 0;
            w->weather_vane_bobframe = 0;
        }
    }
    else if ((float)tr_rng_next_double(anim, 16445u) < fabsf(w->wind_speed_current) * 0.5f && ++w->weather_vane_bobframe == 8) {
        w->weather_vane_bobframe = 0;
    }}

static void animate_tiles(tr_tick_world_t *w, tr_rng_stream_t *anim)
{
    w->tile_frame_counter[12]++;
    if (w->tile_frame_counter[12] > 5) {
        w->tile_frame_counter[12] = 0;
        w->tile_frame[12]++;
        if (w->tile_frame[12] >= 10)
            w->tile_frame[12] = 0;
    }

    w->tile_frame_counter[665] = w->tile_frame_counter[12];
    w->tile_frame[665] = w->tile_frame[12];
    w->tile_frame_counter[639]++;
    if (w->tile_frame_counter[639] > 5) {
        w->tile_frame_counter[639] = 0;
        w->tile_frame[639]++;
        if (w->tile_frame[639] >= 10)
            w->tile_frame[639] = 0;
    }

    w->tile_frame_counter[17]++;
    if (w->tile_frame_counter[17] > 5) {
        w->tile_frame_counter[17] = 0;
        w->tile_frame[17]++;
        if (w->tile_frame[17] >= 12)
            w->tile_frame[17] = 0;
    }

    if (++w->tile_frame_counter[133] >= 4) {
        w->tile_frame_counter[133] = 0;
        if (++w->tile_frame[133] >= 6)
            w->tile_frame[133] = 0;
    }

    w->tile_frame_counter[31]++;
    if (w->tile_frame_counter[31] > 10) {
        w->tile_frame_counter[31] = 0;
        w->tile_frame[31]++;
        if (w->tile_frame[31] > 1)
            w->tile_frame[31] = 0;
    }

    w->tile_frame_counter[77]++;
    if (w->tile_frame_counter[77] > 5) {
        w->tile_frame_counter[77] = 0;
        w->tile_frame[77]++;
        if (w->tile_frame[77] >= 12)
            w->tile_frame[77] = 0;
    }

    w->tile_frame_counter[106]++;
    if (w->tile_frame_counter[106] > 4) {
        w->tile_frame_counter[106] = 0;
        w->tile_frame[106]++;
        if (w->tile_frame[106] >= 2)
            w->tile_frame[106] = 0;
    }

    w->tile_frame_counter[207]++;
    if (w->tile_frame_counter[207] > 4) {
        w->tile_frame_counter[207] = 0;
        w->tile_frame[207]++;
        if (w->tile_frame[207] >= 6)
            w->tile_frame[207] = 0;
    }

    w->tile_frame_counter[215]++;
    if (w->tile_frame_counter[215] >= 4) {
        w->tile_frame_counter[215] = 0;
        w->tile_frame[215]++;
        if (w->tile_frame[215] >= 8)
            w->tile_frame[215] = 0;
    }

    w->tile_frame_counter[592]++;
    if (w->tile_frame_counter[592] >= 5) {
        w->tile_frame_counter[592] = 0;
        w->tile_frame[592]++;
        if (w->tile_frame[592] >= 8)
            w->tile_frame[592] = 0;
    }

    w->tile_frame_counter[217]++;
    if (w->tile_frame_counter[217] > 4) {
        w->tile_frame_counter[217] = 0;
        w->tile_frame[217]++;
        if (w->tile_frame[217] >= 5)
            w->tile_frame[217] = 0;
    }

    w->tile_frame_counter[218]++;
    if (w->tile_frame_counter[218] > 4) {
        w->tile_frame_counter[218] = 0;
        w->tile_frame[218]++;
        if (w->tile_frame[218] >= 2)
            w->tile_frame[218] = 0;
    }

    w->tile_frame_counter[219]++;
    if (w->tile_frame_counter[219] > 4) {
        w->tile_frame_counter[219] = 0;
        w->tile_frame[219]++;
        if (w->tile_frame[219] >= 10)
            w->tile_frame[219] = 0;
    }

    w->tile_frame_counter[642]++;
    if (w->tile_frame_counter[642] > 4) {
        w->tile_frame_counter[642] = 0;
        w->tile_frame[642]++;
        if (w->tile_frame[642] >= 6)
            w->tile_frame[642] = 0;
    }

    w->tile_frame_counter[220]++;
    if (w->tile_frame_counter[220] > 4) {
        w->tile_frame_counter[220] = 0;
        w->tile_frame[220]++;
        if (w->tile_frame[220] >= 4)
            w->tile_frame[220] = 0;
    }

    w->tile_frame_counter[231]++;
    if (w->tile_frame_counter[231] > 16) {
        w->tile_frame_counter[231] = 0;
        w->tile_frame[231]++;
        if (w->tile_frame[231] >= 7)
            w->tile_frame[231] = 0;
    }

    w->tile_frame_counter[235]++;
    if (w->tile_frame_counter[235] > 20) {
        w->tile_frame_counter[235] = 0;
        w->tile_frame[235]++;
        if (w->tile_frame[235] >= 4)
            w->tile_frame[235] = 0;
    }

    w->tile_frame_counter[238]++;
    if (w->tile_frame_counter[238] > 20) {
        w->tile_frame_counter[238] = 0;
        w->tile_frame[238]++;
        if (w->tile_frame[238] >= 4)
            w->tile_frame[238] = 0;
    }

    w->tile_frame_counter[243]++;
    if (w->tile_frame_counter[243] > 4) {
        w->tile_frame_counter[243] = 0;
        w->tile_frame[243]++;
        if (w->tile_frame[243] >= 6)
            w->tile_frame[243] = 0;
    }

    w->tile_frame_counter[244]++;
    if (w->tile_frame_counter[244] > 4) {
        w->tile_frame_counter[244] = 0;
        w->tile_frame[244]++;
        if (w->tile_frame[244] >= 6)
            w->tile_frame[244] = 0;
    }

    w->tile_frame_counter[247]++;
    if (w->tile_frame_counter[247] > 4) {
        w->tile_frame_counter[247] = 0;
        w->tile_frame[247]++;
        if (w->tile_frame[247] > 7)
            w->tile_frame[247] = 0;
    }

    w->tile_frame_counter[96]++;
    if (w->tile_frame_counter[96] > 4) {
        w->tile_frame_counter[96] = 0;
        w->tile_frame[96]++;
        if (w->tile_frame[96] > 3)
            w->tile_frame[96] = 0;
    }

    w->tile_frame_counter[171]++;
    if (w->tile_frame_counter[171] > 16) {
        w->tile_frame_counter[171] = 0;
        w->tile_frame[171]++;
        if (w->tile_frame[171] > 3)
            w->tile_frame[171] = 0;
    }

    w->tile_frame_counter[270]++;
    if (w->tile_frame_counter[270] > 8) {
        w->tile_frame_counter[270] = 0;
        w->tile_frame[270]++;
        if (w->tile_frame[270] > 5)
            w->tile_frame[270] = 0;
    }

    int32_t num = w->tile_frame[270];
    w->tile_frame[271] = num;
    w->tile_frame[581] = num;
    w->tile_frame_counter[660]++;
    if (w->tile_frame_counter[660] > 8) {
        w->tile_frame_counter[660] = 0;
        w->tile_frame[660]++;
        if (w->tile_frame[660] > 4)
            w->tile_frame[660] = 0;
    }

    w->tile_frame_counter[272]++;
    if (w->tile_frame_counter[272] >= 10) {
        w->tile_frame_counter[272] = 0;
        w->tile_frame[272]++;
        if (w->tile_frame[272] > 1)
            w->tile_frame[272] = 0;
    }

    w->tile_frame_counter[300]++;
    if (w->tile_frame_counter[300] >= 5) {
        w->tile_frame_counter[300] = 0;
        w->tile_frame[300]++;
        if (w->tile_frame[300] > 6)
            w->tile_frame[300] = 0;
    }

    w->tile_frame_counter[301]++;
    if (w->tile_frame_counter[301] >= 5) {
        w->tile_frame_counter[301] = 0;
        w->tile_frame[301]++;
        if (w->tile_frame[301] > 7)
            w->tile_frame[301] = 0;
    }

    w->tile_frame_counter[302]++;
    if (w->tile_frame_counter[302] >= 5) {
        w->tile_frame_counter[302] = 0;
        w->tile_frame[302]++;
        if (w->tile_frame[302] > 3)
            w->tile_frame[302] = 0;
    }

    w->tile_frame_counter[303]++;
    if (w->tile_frame_counter[303] >= 5) {
        w->tile_frame_counter[303] = 0;
        w->tile_frame[303]++;
        if (w->tile_frame[303] > 4)
            w->tile_frame[303] = 0;
    }

    w->tile_frame_counter[305]++;
    if (w->tile_frame_counter[305] >= 5) {
        w->tile_frame_counter[305] = 0;
        w->tile_frame[305]++;
        if (w->tile_frame[305] > 11)
            w->tile_frame[305] = 0;
    }

    w->tile_frame_counter[306]++;
    if (w->tile_frame_counter[306] >= 5) {
        w->tile_frame_counter[306] = 0;
        w->tile_frame[306]++;
        if (w->tile_frame[306] > 11)
            w->tile_frame[306] = 0;
    }

    w->tile_frame_counter[307]++;
    if (w->tile_frame_counter[307] >= 5) {
        w->tile_frame_counter[307] = 0;
        w->tile_frame[307]++;
        if (w->tile_frame[307] > 1)
            w->tile_frame[307] = 0;
    }

    w->tile_frame_counter[308]++;
    if (w->tile_frame_counter[308] >= 5) {
        w->tile_frame_counter[308] = 0;
        w->tile_frame[308]++;
        if (w->tile_frame[308] > 7)
            w->tile_frame[308] = 0;
    }

    w->tile_frame_counter[314]++;
    if (w->tile_frame_counter[314] >= 10) {
        w->tile_frame_counter[314] = 0;
        w->tile_frame[314]++;
        if (w->tile_frame[314] > 4)
            w->tile_frame[314] = 0;
    }

    w->tile_frame_counter[326]++;
    if (w->tile_frame_counter[326] >= 5) {
        w->tile_frame_counter[326] = 0;
        w->tile_frame[326]++;
        if (w->tile_frame[326] > 7)
            w->tile_frame[326] = 0;
    }

    w->tile_frame_counter[327]++;
    if (w->tile_frame_counter[327] >= 10) {
        w->tile_frame_counter[327] = 0;
        w->tile_frame[327]++;
        if (w->tile_frame[327] > 7)
            w->tile_frame[327] = 0;
    }

    w->tile_frame_counter[345]++;
    if (w->tile_frame_counter[345] >= 10) {
        w->tile_frame_counter[345] = 0;
        w->tile_frame[345]++;
        if (w->tile_frame[345] > 7)
            w->tile_frame[345] = 0;
    }

    w->tile_frame_counter[458]++;
    if (w->tile_frame_counter[458] >= 10) {
        w->tile_frame_counter[458] = 0;
        w->tile_frame[458]++;
        if (w->tile_frame[458] > 7)
            w->tile_frame[458] = 0;
    }

    w->tile_frame_counter[459]++;
    if (w->tile_frame_counter[459] >= 10) {
        w->tile_frame_counter[459] = 0;
        w->tile_frame[459]++;
        if (w->tile_frame[459] > 7)
            w->tile_frame[459] = 0;
    }

    w->tile_frame_counter[336]++;
    if (w->tile_frame_counter[336] >= 5) {
        w->tile_frame_counter[336] = 0;
        w->tile_frame[336]++;
        if (w->tile_frame[336] > 3)
            w->tile_frame[336] = 0;
    }

    w->tile_frame_counter[328]++;
    if (w->tile_frame_counter[328] >= 5) {
        w->tile_frame_counter[328] = 0;
        w->tile_frame[328]++;
        if (w->tile_frame[328] > 7)
            w->tile_frame[328] = 0;
    }

    w->tile_frame_counter[329]++;
    if (w->tile_frame_counter[329] >= 5) {
        w->tile_frame_counter[329] = 0;
        w->tile_frame[329]++;
        if (w->tile_frame[329] > 7)
            w->tile_frame[329] = 0;
    }

    int32_t num2 = 20;
    if (++w->tile_frame_counter[507] >= num2 * 8)
        w->tile_frame_counter[507] = 0;

    if (++w->tile_frame_counter[508] >= num2 * 8)
        w->tile_frame_counter[508] = 0;

    for (int i = 340; i <= 344; i++) {
        w->tile_frame_counter[i]++;
        if (w->tile_frame_counter[i] >= 5) {
            w->tile_frame_counter[i] = 0;
            w->tile_frame[i]++;
            if (w->tile_frame[i] > 3)
                w->tile_frame[i] = 0;
        }
    }

    w->tile_frame_counter[351]++;
    if (w->tile_frame_counter[351] >= 5) {
        w->tile_frame_counter[351] = 0;
        w->tile_frame[351]++;
        if (w->tile_frame[351] > 2)
            w->tile_frame[351] = 0;
    }

    w->tile_frame_counter[354]++;
    if (w->tile_frame_counter[354] >= 5) {
        w->tile_frame_counter[354] = 0;
        w->tile_frame[354]++;
        if (w->tile_frame[354] >= 8)
            w->tile_frame[354] = 0;
    }

    w->tile_frame[355] = w->tile_frame[354];
    w->tile_frame_counter[377]++;
    if (w->tile_frame_counter[377] >= 5) {
        w->tile_frame_counter[377] = 0;
        w->tile_frame[377]++;
        if (w->tile_frame[377] >= 4)
            w->tile_frame[377] = 0;
    }

    w->tile_frame_counter[379]++;
    if (w->tile_frame_counter[379] >= 10) {
        w->tile_frame_counter[379] = 0;
        w->tile_frame[379]++;
        if (w->tile_frame[379] >= 4)
            w->tile_frame[379] = 0;
    }

    if (++w->tile_frame_counter[390] >= 8) {
        w->tile_frame_counter[390] = 0;
        if (++w->tile_frame[390] >= 7)
            w->tile_frame[390] = 0;
    }

    if (++w->tile_frame_counter[228] >= 5) {
        w->tile_frame_counter[228] = 0;
        if (++w->tile_frame[228] >= 3)
            w->tile_frame[228] = 0;
    }

    if (++w->tile_frame_counter[405] >= 5) {
        w->tile_frame_counter[405] = 0;
        if (++w->tile_frame[405] >= 8)
            w->tile_frame[405] = 0;
    }

    if (++w->tile_frame_counter[406] >= 8) {
        w->tile_frame_counter[406] = 0;
        if (++w->tile_frame[406] >= 6)
            w->tile_frame[406] = 0;
    }

    if (++w->tile_frame_counter[452] >= 5) {
        w->tile_frame_counter[452] = 0;
        if (++w->tile_frame[452] >= 15)
            w->tile_frame[452] = 0;
    }

    if (++w->tile_frame_counter[455] >= 5) {
        w->tile_frame_counter[455] = 0;
        if (++w->tile_frame[455] >= 6)
            w->tile_frame[455] = 0;
    }

    if (++w->tile_frame_counter[499] >= 5) {
        w->tile_frame_counter[499] = 0;
        if (++w->tile_frame[499] >= 8)
            w->tile_frame[499] = 0;
    }

    if (++w->tile_frame_counter[129] >= 8) {
        w->tile_frame_counter[129] = 0;
        if (++w->tile_frame[129] >= 6)
            w->tile_frame[129] = 0;
    }

    w->tile_frame_counter[453] += tr_rng_next_max(anim, 3, 16293u);
    if (++w->tile_frame_counter[453] >= 60)
        w->tile_frame_counter[453] = 0;

    if (++w->tile_frame[412] >= 240)
        w->tile_frame[412] = 0;

    w->tile_frame_counter[456] += tr_rng_next_max(anim, 3, 16300u);
    if (++w->tile_frame_counter[456] >= 80)
        w->tile_frame_counter[456] = 0;

    if (++w->tile_frame[456] >= 240)
        w->tile_frame[456] = 0;

    if (++w->tile_frame_counter[410] >= 8) {
        w->tile_frame_counter[410] = 0;
        if (++w->tile_frame[410] >= 8)
            w->tile_frame[410] = 0;
    }

    if (++w->tile_frame_counter[480] >= 8) {
        w->tile_frame_counter[480] = 0;
        if (++w->tile_frame[480] >= 8)
            w->tile_frame[480] = 0;
    }

    if (++w->tile_frame_counter[509] >= 8) {
        w->tile_frame_counter[509] = 0;
        if (++w->tile_frame[509] >= 8)
            w->tile_frame[509] = 0;
    }

    if (++w->tile_frame_counter[657] >= 8) {
        w->tile_frame_counter[657] = 0;
        if (++w->tile_frame[657] >= 8)
            w->tile_frame[657] = 0;
    }

    if (++w->tile_frame_counter[658] >= 4) {
        w->tile_frame_counter[658] = 0;
        if (++w->tile_frame[658] >= 10)
            w->tile_frame[658] = 0;
    }

    if (++w->tile_frame_counter[421] >= 4) {
        w->tile_frame_counter[421] = 0;
        if (++w->tile_frame[421] >= 4)
            w->tile_frame[421] = 0;
    }

    if (++w->tile_frame_counter[422] >= 4) {
        w->tile_frame_counter[422] = 0;
        if (--w->tile_frame[422] < 0)
            w->tile_frame[422] = 3;
    }

    if (++w->tile_frame_counter[463] >= 10) {
        w->tile_frame_counter[463] = 0;
        if (++w->tile_frame[463] >= 6)
            w->tile_frame[463] = 0;
    }

    if (++w->tile_frame_counter[464] >= 5) {
        w->tile_frame_counter[464] = 0;
        if (++w->tile_frame[464] >= 23)
            w->tile_frame[464] = 0;
    }

    if (++w->tile_frame_counter[485] >= 20)
        w->tile_frame_counter[485] = 0;

    if (++w->tile_frame_counter[491] >= 40)
        w->tile_frame_counter[491] = 0;

    if (++w->tile_frame_counter[564] >= 5) {
        w->tile_frame_counter[564] = 0;
        w->tile_frame[564]++;
        if (w->tile_frame[564] >= 36)
            w->tile_frame[564] = 0;
    }

    if (++w->tile_frame_counter[593] >= 5) {
        w->tile_frame_counter[593] = 0;
        w->tile_frame[593]++;
        if (w->tile_frame[593] >= 9)
            w->tile_frame[593] = 5;
    }

    if (++w->tile_frame_counter[594] >= 5) {
        w->tile_frame_counter[594] = 0;
        w->tile_frame[594]++;
        if (w->tile_frame[594] >= 9)
            w->tile_frame[594] = 5;
    }

    if (++w->tile_frame_counter[614] >= 5) {
        w->tile_frame_counter[614] = 0;
        w->tile_frame[614]++;
        if (w->tile_frame[614] >= 6)
            w->tile_frame[614] = 0;
    }

    if (++w->tile_frame_counter[565] >= 4) {
        w->tile_frame_counter[565] = 0;
        w->tile_frame[565]++;
        if (w->tile_frame[565] >= 5)
            w->tile_frame[565] = 0;
    }

    if (++w->tile_frame_counter[572] >= 6) {
        w->tile_frame_counter[572] = 0;
        if (++w->tile_frame[572] >= 4)
            w->tile_frame[572] = 0;
    }

    if (++w->tile_frame_counter[597] >= 64)
        w->tile_frame_counter[597] = 0;

    int32_t num3 = wind_step(w->wind_speed_current, 1);
    w->tile_frame_counter[489] += num3;
    w->tile_frame_counter[489] %= 320;
    if (w->tile_frame_counter[489] < 0)
        w->tile_frame_counter[489] += 320;

    animate_weather_vane(w, anim);
    int32_t num4 = wind_step(w->wind_speed_current, 1);
    w->tile_frame_counter[493] += num4;
    w->tile_frame_counter[493] %= 120;
    if (w->tile_frame_counter[493] < 0)
        w->tile_frame_counter[493] += 120;

    /* TileLoader.AnimateTiles(); (no mods) */

    /* AnimateTiles_CritterCages (Main.cs:12124) returns while Main.critterCage is false: only TileDrawing sets it, at draw, and the tape draws no tiles. */}

static void animate_walls(tr_tick_world_t *w)
{
    w->wall_frame_counter[136]++;
    if (w->wall_frame_counter[136] >= 5) {
        w->wall_frame_counter[136] = 0;
        w->wall_frame[136]++;
        if (w->wall_frame[136] > 7)
            w->wall_frame[136] = 0;
    }

    w->wall_frame_counter[137]++;
    if (w->wall_frame_counter[137] >= 10) {
        w->wall_frame_counter[137] = 0;
        w->wall_frame[137]++;
        if (w->wall_frame[137] > 7)
            w->wall_frame[137] = 0;
    }

    int32_t num = 226;
    w->wall_frame_counter[num]++;
    if (w->wall_frame_counter[num] >= 10) {
        w->wall_frame_counter[num] = 0;
        w->wall_frame[num]++;
        if (w->wall_frame[num] > 7)
            w->wall_frame[num] = 0;
    }

    num = 227;
    w->wall_frame_counter[num]++;
    if (w->wall_frame_counter[num] >= 5) {
        w->wall_frame_counter[num] = 0;
        w->wall_frame[num]++;
        if (w->wall_frame[num] > 7)
            w->wall_frame[num] = 0;
    }

    num = 225;
    w->wall_frame_counter[num]++;
    if (w->wall_frame_counter[num] >= 5) {
        w->wall_frame_counter[num] = 0;
        w->wall_frame[num]++;
        if (w->wall_frame[num] > 1)
            w->wall_frame[num] = 0;
    }

    w->wall_frame_counter[172]++;
    if (w->wall_frame_counter[172] >= 10) {
        w->wall_frame_counter[172] = 0;
        w->wall_frame[172]++;
        if (w->wall_frame[172] > 7)
            w->wall_frame[172] = 0;
    }

    w->wall_frame_counter[168]++;
    if (w->wall_frame_counter[168] >= 5) {
        w->wall_frame_counter[168] = 0;
        w->wall_frame[168]++;
        if (w->wall_frame[168] > 7)
            w->wall_frame[168] = 0;
    }

    w->wall_frame_counter[169]++;
    if (w->wall_frame_counter[169] >= 5) {
        w->wall_frame_counter[169] = 0;
        w->wall_frame[169]++;
        if (w->wall_frame[169] > 7)
            w->wall_frame[169] = 0;
    }

    int32_t num2 = 20;
    if (++w->wall_frame_counter[242] >= num2 * 8)
        w->wall_frame_counter[242] = 0;

    if (++w->wall_frame_counter[243] >= num2 * 8)
        w->wall_frame_counter[243] = 0;

    /* WallLoader.AnimateWalls(); (no mods) */

    w->wall_frame_counter[144]++;
    int32_t num3 = 5;
    int32_t num4 = 10;
    if (w->wall_frame_counter[144] < num3) {
        w->wall_frame[144] = 0;
        return;
    }

    if (w->wall_frame_counter[144] < num3) {
        w->wall_frame[144] = 1;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * 2) {
        w->wall_frame[144] = 2;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * 3) {
        w->wall_frame[144] = 3;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * 4) {
        w->wall_frame[144] = 4;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * 5) {
        w->wall_frame[144] = 5;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * 6) {
        w->wall_frame[144] = 6;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * 7) {
        w->wall_frame[144] = 7;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * (8 + num4)) {
        w->wall_frame[144] = 8;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * (9 + num4)) {
        w->wall_frame[144] = 7;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * (10 + num4)) {
        w->wall_frame[144] = 6;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * (11 + num4)) {
        w->wall_frame[144] = 5;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * (12 + num4)) {
        w->wall_frame[144] = 4;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * (13 + num4)) {
        w->wall_frame[144] = 3;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * (14 + num4)) {
        w->wall_frame[144] = 2;
        return;
    }

    if (w->wall_frame_counter[144] < num3 * (15 + num4)) {
        w->wall_frame[144] = 1;
        return;
    }

    w->wall_frame[144] = 0;
    if (w->wall_frame_counter[144] > num3 * (16 + num4 * 2))
        w->wall_frame_counter[144] = 0;}

/* Restore steps ------------------------------------------------------------ */

static void reset_wind_counter(tr_tick_sim_t *sim, int reset_extreme)
{
    /* Main.ResetWindCounter Main.cs:50971-50977 with the 0083 seed:
     * new FastRandom(LuminiteClientFrame.NextWindSeed()). */
    tr_fast_random_t fr;
    int32_t seed = tr_rng_next(&sim->client.wind, 50973u);
    tr_fast_random_init_i32(&fr, seed);
    sim->world.wind_counter = tr_fast_random_next_range(&fr, 900, 2701);
    if (reset_extreme)
        sim->world.extreme_wind_counter = tr_fast_random_next_range(&fr, 10, 31);
}

void tr_client_reset_wind_counter(tr_tick_sim_t *sim, int reset_extreme)
{
    reset_wind_counter(sim, reset_extreme);
}

/* WorldFile.CheckSavedOreTiers (WorldFile.cs:587-623) over
 * WorldGen.CountTileTypesInWorld (WorldGen.cs:65152). */
static void check_saved_ore_tiers(tr_tick_sim_t *sim)
{
    static const uint16_t types[8] = { 7, 166, 6, 167, 9, 168, 8, 169 };
    int32_t counts[8] = { 0 };
    tr_tick_world_t *g = &sim->world;
    const tr_world_t *w;
    int32_t i, j, k;

    if (g->world_gen_saved_ore_tiers_copper != -1 && g->world_gen_saved_ore_tiers_iron != -1
        && g->world_gen_saved_ore_tiers_silver != -1 && g->world_gen_saved_ore_tiers_gold != -1)
        return;
    if (sim->ck && sim->ck->world_owned) {
        w = &sim->ck->world;
        for (i = 0; i < g->max_tiles_x && i < w->width; i++) {
            size_t col = (size_t)i * (size_t)w->height;
            for (j = 0; j < g->max_tiles_y && j < w->height; j++) {
                size_t id = col + (size_t)j;
                if (!(w->state[id].bits & TR_STATE_ACTIVE))
                    continue;
                for (k = 0; k < 8; k++) {
                    if (types[k] == w->tile_type[id]) {
                        counts[k]++;
                        break;
                    }
                }
            }
        }
    }
    g->world_gen_saved_ore_tiers_copper = counts[0] > counts[1] ? 7 : 166;
    g->world_gen_saved_ore_tiers_iron = counts[2] > counts[3] ? 6 : 167;
    g->world_gen_saved_ore_tiers_silver = counts[4] > counts[5] ? 9 : 168;
    g->world_gen_saved_ore_tiers_gold = counts[6] > counts[7] ? 8 : 169;
}

/* NPC.setFireFlyChance NPC.cs:76119-76157. main / gen are the 0083 load
 * streams. */
static void set_fire_fly_chance(tr_tick_world_t *g, tr_rng_stream_t *main_s, tr_rng_stream_t *gen_s)
{
    if (tr_rng_next_max(gen_s, 9, 76124u) == 0) {
        g->npc_fire_fly_chance = tr_rng_next_range(main_s, 5, 10, 76125u);
        g->npc_fire_fly_friendly = tr_rng_next_range(main_s, 1, 4, 76126u);
        g->npc_fire_fly_multiple = tr_rng_next_range(main_s, 3, 8, 76127u);
    } else if (tr_rng_next_max(gen_s, 3, 76129u) == 0) {
        g->npc_fire_fly_chance = 999999;
        g->npc_fire_fly_friendly = 999999;
        g->npc_fire_fly_multiple = 999999;
    } else {
        g->npc_fire_fly_chance = tr_rng_next_range(main_s, 10, 60, 76135u);
        g->npc_fire_fly_friendly = tr_rng_next_range(main_s, 2, 15, 76136u);
        g->npc_fire_fly_multiple = tr_rng_next_range(main_s, 6, 30, 76137u);
    }
    if (tr_rng_next_max(main_s, 3, 76140u) == 0) {
        g->npc_butterfly_chance = 999999;
        g->npc_stink_bug_chance = tr_rng_next_range(main_s, 1, 14, 76142u);
        if (tr_rng_next_max(gen_s, 5, 76143u) == 0)
            g->npc_stink_bug_chance = 999999;
    } else {
        g->npc_stink_bug_chance = 999999;
        g->npc_butterfly_chance = tr_rng_next_range(main_s, 1, 21, 76148u);
        if (tr_rng_next_max(gen_s, 5, 76149u) == 0)
            g->npc_butterfly_chance = 999999;
    }
    if (g->tenth_anniversary_world) {
        int32_t a = tr_f32_to_i32((float)g->npc_fire_fly_chance * 0.5f);
        int32_t b = tr_f32_to_i32((float)g->npc_butterfly_chance * 0.5f);
        g->npc_fire_fly_chance = a > 1 ? a : 1;
        g->npc_butterfly_chance = b > 1 ? b : 1;
    }
}

/* NPC.SetWorldSpecificMonstersByWorldID NPC.cs:11651-11679. */
static void set_world_specific_monsters(tr_tick_world_t *g)
{
    tr_unified_random_t r;
    int32_t num, num2, i, j;

    tr_urand_init(&r, g->world_id);
    num = tr_urand_next_max(&r, 3);
    num2 = tr_urand_next_max(&r, 3);
    while (num == num2)
        num = tr_urand_next_max(&r, 3);
    for (i = 0; i < 2; i++) {
        int32_t num3 = i == 1 ? num2 : num;
        for (j = 0; j < 3; j++) {
            switch (num3) {
            case 0:
                g->npc_cavern_monster_type[i][j] = tr_urand_next_range(&r, 494, 496);
                break;
            case 1:
                g->npc_cavern_monster_type[i][j] = tr_urand_next_range(&r, 496, 498);
                break;
            default:
                g->npc_cavern_monster_type[i][j] = tr_urand_next_range(&r, 498, 507);
                break;
            }
        }
    }
}

/* LuminiteClientFrame.WorldLoadStatics: the tail of WorldFile.LoadWorld
 * (WorldFile.cs:510-560) a scenario never ran. Main.rand and genRand draws
 * come from the load streams, so the world streams are untouched. */
static void world_load_statics(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    tr_rng_stream_t main_s;
    tr_rng_stream_t gen_s;
    int i, j, caverns = 1;

    tr_rng_stream_init(&main_s, TR_RNG_STREAM_MAIN);
    tr_rng_stream_init(&gen_s, TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&main_s, TR_CLIENT_LOAD_SEED);
    tr_rng_stream_seed(&gen_s, TR_CLIENT_LOAD_SEED + 1);
    check_saved_ore_tiers(sim);
    if (g->weather_counter == 0)
        g->weather_counter = tr_rng_next_range(&gen_s, 3600, 18000, 552u);
    if (g->npc_fire_fly_chance == 0 && g->npc_butterfly_chance == 0 && g->npc_stink_bug_chance == 0)
        set_fire_fly_chance(g, &main_s, &gen_s);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            caverns &= g->npc_cavern_monster_type[i][j] == 0;
    if (caverns)
        set_world_specific_monsters(g);
    /* ResetWindCounter(true) (WorldGen.cs:2942) when the scenario left both 0. */
    if (g->wind_counter == 0 && g->extreme_wind_counter == 0)
        reset_wind_counter(sim, 1);
}

/* DoDraw_UpdateCameraPosition's formula (Main.cs:54246-54247, 54517). */
static void camera_formula(tr_tick_sim_t *sim, tr_tick_vec2_t *out)
{
    tr_tick_player_t *p = &sim->players[sim->world.my_player];
    out->x = (float)tr_f32_to_i32(p->position.x + (float)p->width * 0.5f
                                  - (float)(TR_CLIENT_SCREEN_WIDTH / 2));
    out->y = (float)tr_f32_to_i32(p->position.y + (float)p->height - 21.0f
                                  - (float)(TR_CLIENT_SCREEN_HEIGHT / 2) + p->gfx_off_y);
}

int tr_client_frame_start(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    int32_t me = g->my_player;
    int32_t i;

    if (me < 0 || me >= sim->player_count || me >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "client frame: myPlayer");
    /* LuminiteClientFrame.BeginStreams. */
    tr_rng_stream_init(&sim->client.cosmetic, TR_RNG_STREAM_MAIN);
    tr_rng_stream_init(&sim->client.anim, TR_RNG_STREAM_MAIN);
    tr_rng_stream_init(&sim->client.wind, TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->client.cosmetic, TR_CLIENT_COSMETIC_SEED);
    tr_rng_stream_seed(&sim->client.anim, TR_CLIENT_ANIM_SEED);
    tr_rng_stream_seed(&sim->client.wind, TR_CLIENT_WIND_SEED);
    tr_waterfall_reset(sim);
    tr_client_skies_reset(sim);
    /* PinTickIdentity full mode under 0083 and LuminiteClientFrame.Start. */
    g->ded_serv = 0;
    g->screen_width = TR_CLIENT_SCREEN_WIDTH;
    g->screen_height = TR_CLIENT_SCREEN_HEIGHT;
    g->qa_style = 1;
    g->gfx_quality = 1.0f;
    g->wave_quality = 3;
    g->use_heat_distortion = 1;
    g->use_storm_effects = 1;
    g->show_item_text = 1;
    /* Strip 0104: a focused window, Game.IsActive and Main.hasFocus true
     * (DoUpdate copies IsActive to hasFocus, Main.cs 14709). */
    g->has_focus = 1;
    /* RepairValueDefaults: Player.talkNPC is outside the schema; the
     * constructor's -1, not the restore's 0. */
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++)
        if (sim->players[i].active)
            sim->player_talk_npc[i] = -1;
    camera_formula(sim, &g->screen_position);
    g->screen_last_position = g->screen_position;
    /* PinOutsideSchema, then WorldLoadStatics (in that order on the oracle). */
    sim->client.cloud_bg_active = 0.f;
    sim->client.cloud_bg_alpha = 0.f;
    sim->client.partial_world_event_updates = 0.0;
    world_load_statics(sim);
    /* LightingEngine: Lighting.Initialize -> Rebuild (empty areas), state
     * pinned to ExportMetrics before the first draw. */
    sim->client.light_state = TR_LIGHT_EXPORT_METRICS;
    /* Strip 0088 (LuminiteTickHarness.SeedTapeGenerators): the light map's
     * FastRandom seeds. */
    tr_light_reset(sim);
    sim->client.disco_style = 0;
    sim->client.frame_clock = 0;
    sim->client.instant_bg_counter = 0;
    memset(&sim->client.active_area, 0, sizeof(sim->client.active_area));
    memset(&sim->client.working_area, 0, sizeof(sim->client.working_area));
    sim->client.camera_pan_black = 0;
    sim->client.trigger_mouse_left = 0;
    sim->client.trigger_mouse_right = 0;
    sim->client.particle_over_count = 0;
    sim->client.on = 1;
    sim->client_scene_scan = 1;
    return TR_TICK_OK;
}

/* Lighting ----------------------------------------------------------------- */

static tr_client_rect_t rect_inflate(tr_client_rect_t r, int32_t d)
{
    r.x -= d;
    r.y -= d;
    r.w += 2 * d;
    r.h += 2 * d;
    return r;
}

/* LightingEngine.ExportToMiniMap LightingEngine.cs:239-264: the bounds and
 * Main.updateMap (Main.Map itself is presentation). */
static void export_to_minimap(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    tr_client_rect_t a = sim->client.active_area;
    int32_t l, t, r, b;

    if (!g->map_enabled || a.w <= 0 || a.h <= 0)
        return;
    a.x += 28;
    a.y += 28;
    a.w -= 56;
    a.h -= 56;
    /* Rectangle.Intersect with (0,0,maxTilesX,maxTilesY) inflated by -40. */
    l = a.x > 40 ? a.x : 40;
    t = a.y > 40 ? a.y : 40;
    r = a.x + a.w < g->max_tiles_x - 40 ? a.x + a.w : g->max_tiles_x - 40;
    b = a.y + a.h < g->max_tiles_y - 40 ? a.y + a.h : g->max_tiles_y - 40;
    if (r < l || b < t)
        l = t = r = b = 0;
    g->map_min_x = l;
    g->map_min_y = t;
    g->map_max_x = r;
    g->map_max_y = b;
    g->update_map = 1;
}

/* LightingEngine.ProcessArea LightingEngine.cs:66-101. */
static int process_area(tr_tick_sim_t *sim, tr_client_rect_t area)
{
    tr_tick_world_t *g = &sim->world;
    tr_client_rect_t tmp;
    int rc;

    g->render_count = (g->render_count + 1) % 4;
    switch (sim->client.light_state) {
    case TR_LIGHT_MINIMAP_UPDATE:
        if (g->map_delay > 0)
            g->map_delay--;
        else
            export_to_minimap(sim);
        break;
    case TR_LIGHT_EXPORT_METRICS:
        /* SceneMetrics.ScanAndExportToMain (player lane, src/player/biomes.c). */
        rc = tr_scene_metrics_lighting_step(sim);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case TR_LIGHT_SCAN:
        sim->client.working_area = rect_inflate(area, 28);
        if (sim->rl_skip_light)
            break; /* RL fast path: no light map (presentation only). */
        rc = tr_light_scan(sim, sim->client.working_area.x, sim->client.working_area.y,
                           sim->client.working_area.w, sim->client.working_area.h);
        if (rc == TR_TICK_OK)
            rc = tr_light_log_scan(sim);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    default:
        if (sim->rl_skip_light) {
            /* RL fast path: drop the per-frame lights, keep the area swap
             * (export_to_minimap reads the active area). */
            sim->light.per_frame_count = 0;
            tmp = sim->client.active_area;
            sim->client.active_area = sim->client.working_area;
            sim->client.working_area = tmp;
            break;
        }
        /* Blur, then Present swaps the maps and the processed areas
         * (LightingEngine.cs:121-131). */
        rc = tr_light_blur_present(sim);
        if (rc != TR_TICK_OK)
            return rc;
        tmp = sim->client.active_area;
        sim->client.active_area = sim->client.working_area;
        sim->client.working_area = tmp;
        rc = tr_light_log_present(sim);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    }
    sim->client.light_state = (sim->client.light_state + 1) % 4;
    return TR_TICK_OK;
}

/* Lighting.LightTiles over (firstTileX, lastTileX, firstTileY, lastTileY). */
static int light_tiles(tr_tick_sim_t *sim, int32_t x0, int32_t x1, int32_t y0, int32_t y1)
{
    tr_client_rect_t area;
    sim->world.render = 1;
    tr_light_update_global_brightness(sim);
    area.x = x0;
    area.y = y0;
    area.w = x1 - x0;
    area.h = y1 - y0;
    return process_area(sim, area);
}

/* Main.GetAreaToLight Main.cs:55534-55547 (zoom 1: Camera.ScaledPosition is
 * screenPosition, ScaledSize the screen). */
static void area_to_light(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    float sx = g->screen_position.x;
    float sy = g->screen_position.y;
    sim->client.first_tile_x = floor_div16(sx) - 1;
    sim->client.last_tile_x = floor_div16(sx + (float)g->screen_width) + 2;
    sim->client.first_tile_y = floor_div16(sy) - 1;
    sim->client.last_tile_y = floor_div16(sy + (float)g->screen_height) + 2;
}

int tr_client_light_tiles(tr_tick_sim_t *sim)
{
    return light_tiles(sim, sim->client.first_tile_x, sim->client.last_tile_x,
                       sim->client.first_tile_y, sim->client.last_tile_y);
}

/* Strip 0090: background style, water style and the frame clock --------- */

#define ZB(b, n) (((b).value & (uint8_t)(1u << (n))) != 0)

int32_t tr_client_preferred_bg_style(tr_tick_sim_t *sim)
{
    /* Main.GetPreferredBGStyleForPlayer Main.cs:55736-55797 (no mods). */
    tr_tick_world_t *g = &sim->world;
    const tr_tick_player_t *p = &sim->players[g->my_player];
    tr_scene_env_t env;
    int32_t num;
    int32_t num2 = (int32_t)((g->screen_position.x + (float)(g->screen_width / 2)) / 16.f);
    int32_t ox = (int32_t)(g->screen_position.x + (float)(g->screen_width / 2)) / 16;
    int32_t oy = (int32_t)(g->screen_position.y + (float)(g->screen_height / 2)) / 16;
    int ocean;
    int32_t honey = g->scene_metrics.tile_counts[229];
    (void)tr_scene_env_get(sim, &env);
    /* WorldGen.oceanDepths WorldGen.cs:6132-6141; oceanLevel 963, beachDistance 380. */
    ocean = !((double)oy > (g->world_surface + g->rock_layer) / 2.0 + 40.0)
            && (ox < 380 || ox > g->max_tiles_x - 380);
    if (ocean) {
        num = ZB(p->zone1, 2) ? 6
            : (ZB(p->zone1, 1) ? ((env.blood_tiles <= env.evil_tiles) ? 1 : 8)
               : (ZB(p->zone1, 6) ? 8 : ((honey <= 400) ? 4 : 3)));
    } else if (ZB(p->zone2, 6)) {
        num = 9;
    } else if (ZB(p->zone2, 5)) {
        num = ZB(p->zone1, 1) ? 5 : (ZB(p->zone1, 6) ? 5 : (!ZB(p->zone1, 2) ? 2 : 5));
    } else if (ZB(p->zone1, 2)) {
        num = 6;
    } else if (ZB(p->zone1, 1)) {
        num = (env.blood_tiles <= env.evil_tiles) ? 1 : 8;
    } else if (ZB(p->zone1, 6)) {
        num = 8;
    } else if (ZB(p->zone1, 4)) {
        num = 3;
    } else if (ZB(p->zone1, 5)) {
        num = 7;
    } else {
        num = 0;
        if (num2 >= g->tree_x[0]) {
            if (g->world_gen_tree_bg1 != g->world_gen_tree_bg2 && num2 < g->tree_x[1])
                num = 10;
            else if (g->world_gen_tree_bg1 != g->world_gen_tree_bg3 && num2 < g->tree_x[2])
                num = 11;
            else if (g->world_gen_tree_bg1 != g->world_gen_tree_bg4)
                num = 12;
        }
    }
    return num;
}

static int32_t calculate_water_style(tr_tick_sim_t *sim)
{
    /* Main.CalculateWaterStyle Main.cs:49683-49745. SceneMetrics.ActiveFountainColor
     * is a VisualScanArea auto-property the port does not compute (-1 without a
     * fountain on screen); no mods. */
    tr_tick_world_t *g = &sim->world;
    const tr_tick_player_t *p = &sim->players[g->my_player];
    tr_scene_env_t env;
    (void)tr_scene_env_get(sim, &env);
    if (env.active_fountain_color >= 0)
        return env.active_fountain_color;
    if (g->blood_moon && !g->day_time)
        return 9;
    switch (g->bg_style) {
    case 1:
        return 2;
    case 5:
        if (env.evil_tiles > env.holy_tiles && env.evil_tiles > env.blood_tiles)
            return 2;
        if (env.holy_tiles > env.blood_tiles)
            return 4;
        return 10;
    case 3:
        return 3;
    case 8:
        return 10;
    case 6:
        return 4;
    case 7:
        return 5;
    case 2:
        if (g->remix_world)
            return 6;
        if ((double)(p->position.y / 16.f) > g->world_surface)
            return 12;
        return 6;
    case 4:
        return 13;
    default:
        if (g->remix_world) {
            if ((double)(g->screen_position.y / 16.f) > g->rock_layer)
                return 7;
            if ((double)(g->screen_position.y / 16.f) > g->world_surface)
                return 8;
        } else {
            if ((double)(g->screen_position.y / 16.f) > g->rock_layer + 40.0) {
                if (ZB(p->zone2, 6))
                    return 7;
                return 8;
            }
            if ((double)(g->screen_position.y / 16.f) > g->world_surface)
                return 7;
        }
        return 0;
    }
}
#undef ZB

static void render_water_style(tr_tick_sim_t *sim)
{
    /* DrawWaters(false) Main.cs:49759-49775: the style and the liquid alphas. */
    tr_tick_world_t *g = &sim->world;
    int32_t i;
    g->water_style = calculate_water_style(sim);
    for (i = 0; i < 15; i++) {
        /* IsLiquidStyleWater: CalculateWaterStyle never returns 1 or 11. */
        if (g->water_style != i)
            g->liquid_alpha[i] = g->liquid_alpha[i] - 0.2f > 0.f ? g->liquid_alpha[i] - 0.2f : 0.f;
        else
            g->liquid_alpha[i] = g->liquid_alpha[i] + 0.2f < 1.f ? g->liquid_alpha[i] + 0.2f : 1.f;
    }
}

/* Strip 0089: the sky and light inputs ----------------------------------- */

typedef struct {
    int isInGameMenuOrIsServer;
    float CorruptionBiomeInfluence, CrimsonBiomeInfluence, JungleBiomeInfluence;
    float MushroomBiomeInfluence, GraveyardInfluence;
    int BloodMoonActive, LanternNightActive;
} sb_info_t;

#define SB_WHITE ((tr_tick_color_t){ 255, 255, 255, 255 })
#define SB_DONT_STARVE(line) do { if (MW->dont_starve_world) \
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, \
                                "UNIMPLEMENTED DontStarveSeed in SetBackColor Main.cs:%d", (line)); } while (0)

static float sb_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp: value1 + (value2 - value1) * amount. */
    return a + (b - a) * t;
}

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wfloat-conversion"
#endif
#include "set_back_color.inc"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* DoDraw's mushroom smoothing, SetBackColor, ApplyColorOfTheSkiesToTiles and
 * UpdateAtmosphereTransparencyToSkyColor (Main.cs:53628-53664, 54838-54873). */
static int sky_colors(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    tr_scene_env_t env;
    sb_info_t info;
    float num5, num6, num;
    tr_tick_color_t c;
    int rc;
    (void)tr_scene_env_get(sim, &env);
    /* SceneMetrics.MushroomTileCount / MushroomTileMax: integer division. */
    num5 = (float)(env.mushroom_tiles / 160);
    num6 = g->smoothed_mushroom_light_influence;
    if (num5 > 0.f) {
        if (num5 > num6)
            num6 += 0.01f;
        if (num5 < num6)
            num6 -= 0.01f;
    } else {
        num6 -= 0.02f;
    }
    if (num6 < 0.f)
        num6 = 0.f;
    if (num6 > 1.f)
        num6 = 1.f;
    g->smoothed_mushroom_light_influence = num6;
    memset(&info, 0, sizeof(info));
    info.isInGameMenuOrIsServer = g->game_menu || g->net_mode == 2;
    info.CorruptionBiomeInfluence = (float)env.evil_tiles / 1000.f;
    info.CrimsonBiomeInfluence = (float)env.blood_tiles / 1000.f;
    info.JungleBiomeInfluence = (float)env.jungle_tiles / 700.f;
    info.MushroomBiomeInfluence = g->smoothed_mushroom_light_influence;
    info.GraveyardInfluence = g->graveyard_visual_intensity;
    /* SceneMetrics.BloodMoonMonolith is not computed (src/player/biomes.c). */
    {
        tr_scene_env_t benv;
        (void)tr_scene_env_get(sim, &benv);
        /* Main.cs 53657: bloodMoon || SceneMetrics.BloodMoonMonolith. */
        info.BloodMoonActive = g->blood_moon || benv.blood_moon_monolith;
    }
    info.LanternNightActive = g->lantern_night_genuine_lanterns || g->lantern_night_manual_lanterns;
    rc = set_back_color(sim, &info);
    if (rc != TR_TICK_OK)
        return rc;
    /* ApplyColorOfTheSkiesToTiles: SkyManager.ProcessTileColor is the
     * identity with no sky active; no mods. */
    c = g->color_of_the_skies;
    g->tile_color.a = 255;
    g->tile_color.r = (uint8_t)((c.r + c.g + c.b + c.r * 7) / 10);
    g->tile_color.g = (uint8_t)((c.r + c.g + c.b + c.g * 7) / 10);
    g->tile_color.b = (uint8_t)((c.r + c.g + c.b + c.b * 7) / 10);
    /* Strip 0107: SkyManager.ProcessTileColor, Main.cs:54850. */
    tr_client_skies_process_tile_color(sim, &g->tile_color);
    /* UpdateAtmosphereTransparencyToSkyColor. */
    num = (float)g->max_tiles_x / 4200.f;
    num *= num;
    g->atmo = (float)((double)((g->screen_position.y + (float)(g->screen_height / 2)) / 16.f - (65.f + 10.f * num))
                      / (g->world_surface / 5.0));
    if (g->atmo < 0.f)
        g->atmo = 0.f;
    if (g->atmo > 1.f)
        g->atmo = 1.f;
    if (g->game_menu || g->net_mode == 2)
        g->atmo = 1.f;
    c = g->color_of_the_skies;
    c.r = (uint8_t)(int32_t)((float)c.r * g->atmo);
    c.g = (uint8_t)(int32_t)((float)c.g * g->atmo);
    c.b = (uint8_t)(int32_t)((float)c.b * g->atmo);
    if ((double)g->atmo <= 0.01) {
        c.r = c.g = c.b = c.a = 0;
    }
    g->color_of_the_skies = c;
    return TR_TICK_OK;
}

/* DoUpdate_AnimateCursorColors, DoUpdate_AnimateTileGlows and
 * DoUpdate_AnimateDiscoRGB (Main.cs:15573-15620, 16654-16702). */
static void animate_colors(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    float num;
    /* CursorColor. */
    g->cursor_alpha += (float)g->cursor_color_direction * 0.015f;
    if (g->cursor_alpha >= 1.f) {
        g->cursor_alpha = 1.f;
        g->cursor_color_direction = -1;
    }
    if ((double)g->cursor_alpha <= 0.6) {
        g->cursor_alpha = 0.6f;
        g->cursor_color_direction = 1;
    }
    num = g->cursor_alpha * 0.3f + 0.7f;
    g->cursor_color.r = (uint8_t)(int32_t)((float)g->mouse_color.r * g->cursor_alpha);
    g->cursor_color.g = (uint8_t)(int32_t)((float)g->mouse_color.g * g->cursor_alpha);
    g->cursor_color.b = (uint8_t)(int32_t)((float)g->mouse_color.b * g->cursor_alpha);
    g->cursor_color.a = (uint8_t)(int32_t)(255.f * num);
    g->cursor_scale = g->cursor_alpha * 0.3f + 0.7f + 0.1f;
    g->mouse_text_color = (uint8_t)(g->mouse_text_color + (uint8_t)g->mouse_text_color_change);
    if (g->mouse_text_color >= 255)
        g->mouse_text_color_change = -1;
    if (g->mouse_text_color <= 190)
        g->mouse_text_color_change = 1;
    g->master_color += (float)g->master_color_dir * 0.05f;
    if (g->master_color > 1.f) {
        g->master_color = 1.f;
        g->master_color_dir = -1;
    }
    if (g->master_color < 0.f) {
        g->master_color = 0.f;
        g->master_color_dir = 1;
    }
    /* Tile glows. */
    g->demon_torch += (float)g->demon_torch_dir * 0.01f;
    if (g->demon_torch > 1.f) {
        g->demon_torch = 1.f;
        g->demon_torch_dir = -1;
    }
    if (g->demon_torch < 0.f) {
        g->demon_torch = 0.f;
        g->demon_torch_dir = 1;
    }
    g->martian_light += (float)g->martian_light_dir * 0.015f;
    if (g->martian_light > 1.f) {
        g->martian_light = 1.f;
        g->martian_light_dir = -1;
    }
    if (g->martian_light < 0.f) {
        g->martian_light = 0.f;
        g->martian_light_dir = 1;
    }
    /* Disco RGB: Main.DiscoStyle is private static (client frame state,
     * 0 at the tape start under 0089). */
    {
        int32_t *st = &sim->client.disco_style;
        const int32_t k = 7;
        if (*st == 0) { g->disco_g += k; if (g->disco_g >= 255) { g->disco_g = 255; (*st)++; } }
        if (*st == 1) { g->disco_r -= k; if (g->disco_r <= 0) { g->disco_r = 0; (*st)++; } }
        if (*st == 2) { g->disco_b += k; if (g->disco_b >= 255) { g->disco_b = 255; (*st)++; } }
        if (*st == 3) { g->disco_g -= k; if (g->disco_g <= 0) { g->disco_g = 0; (*st)++; } }
        if (*st == 4) { g->disco_r += k; if (g->disco_r >= 255) { g->disco_r = 255; (*st)++; } }
        if (*st == 5) { g->disco_b -= k; if (g->disco_b <= 0) { g->disco_b = 0; *st = 0; } }
    }
}

/* Camera modifiers (critters lane) --------------------------------------- */

int tr_client_camera_punch(tr_tick_sim_t *sim, float start_x, float start_y,
                           float dir_x, float dir_y, float strength, float cycles,
                           int32_t frames, float falloff, int32_t uid)
{
    tr_client_frame_t *c = &sim->client;
    int32_t i, j;
    /* RemoveIdenticalModifiers. CameraModifierStack.cs 16-26. */
    if (uid != 0) {
        for (i = c->cam_mod_count - 1; i >= 0; i--) {
            if (c->cam_mod[i].uid == uid) {
                for (j = i; j + 1 < c->cam_mod_count; j++)
                    c->cam_mod[j] = c->cam_mod[j + 1];
                c->cam_mod_count--;
            }
        }
    }
    if (c->cam_mod_count >= (int32_t)(sizeof(c->cam_mod) / sizeof(c->cam_mod[0])))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED camera modifier stack overflow CameraModifierStack.cs:13");
    i = c->cam_mod_count++;
    c->cam_mod[i].start_x = start_x;
    c->cam_mod[i].start_y = start_y;
    c->cam_mod[i].dir_x = dir_x;
    c->cam_mod[i].dir_y = dir_y;
    c->cam_mod[i].strength = strength;
    c->cam_mod[i].cycles = cycles;
    c->cam_mod[i].frames = frames;
    c->cam_mod[i].falloff = falloff;
    c->cam_mod[i].lasted = 0;
    c->cam_mod[i].uid = uid;
    c->cam_mod[i].finished = 0;
    return TR_TICK_OK;
}

static float remap_clamped(float v, float from_min, float from_max, float to_min, float to_max)
{
    /* Utils.Remap -> MathHelper.Lerp(toMin, toMax, GetLerpValue(clamped)). */
    float t;
    if (from_min < from_max) {
        if (v < from_min) t = 0.0f;
        else if (v > from_max) t = 1.0f;
        else t = (v - from_min) / (from_max - from_min);
    } else {
        if (v < from_max) t = 1.0f;
        else if (v > from_min) t = 0.0f;
        else t = (v - from_min) / (from_max - from_min);
    }
    return to_min + (to_max - to_min) * t;
}

static void apply_camera_modifiers(tr_tick_sim_t *sim)
{
    /* CameraModifierStack.ApplyTo + PunchCameraModifier.Update. */
    tr_client_frame_t *c = &sim->client;
    tr_tick_world_t *g = &sim->world;
    float ocx = g->screen_position.x + (float)g->screen_width / 2.0f;
    float ocy = g->screen_position.y + (float)g->screen_height / 2.0f;
    float px = g->screen_position.x, py = g->screen_position.y;
    int32_t i, j;
    for (i = c->cam_mod_count - 1; i >= 0; i--) {
        if (c->cam_mod[i].finished) {
            for (j = i; j + 1 < c->cam_mod_count; j++)
                c->cam_mod[j] = c->cam_mod[j + 1];
            c->cam_mod_count--;
        }
    }
    for (i = 0; i < c->cam_mod_count; i++) {
        float num, num2, num3, dx, dy;
        num = (float)cos((double)((float)c->cam_mod[i].lasted / 60.0f * c->cam_mod[i].cycles
                                  * (3.14159274f * 2.0f)));
        num2 = remap_clamped((float)c->cam_mod[i].lasted, 0.0f, (float)c->cam_mod[i].frames,
                             1.0f, 0.0f);
        dx = c->cam_mod[i].start_x - ocx;
        dy = c->cam_mod[i].start_y - ocy;
        num3 = remap_clamped((float)sqrt((double)(dx * dx + dy * dy)), 0.0f,
                             c->cam_mod[i].falloff, 1.0f, 0.0f);
        if (c->cam_mod[i].falloff == -1.0f)
            num3 = 1.0f;
        px += c->cam_mod[i].dir_x * num * c->cam_mod[i].strength * num2 * num3;
        py += c->cam_mod[i].dir_y * num * c->cam_mod[i].strength * num2 * num3;
        c->cam_mod[i].lasted++;
        if (c->cam_mod[i].lasted >= c->cam_mod[i].frames)
            c->cam_mod[i].finished = 1;
    }
    g->screen_position.x = px;
    g->screen_position.y = py;
}

/* Camera ------------------------------------------------------------------- */

/* Main.ClampScreenPositionToWorld Main.cs:55549-55556 (zoom 1, no
 * GameViewMatrix translation). Utils.Round = (float)Math.Round. */
static void clamp_screen(tr_tick_world_t *g)
{
    float x0 = (float)rint((double)(g->left_world + 656.0f));
    float y0 = (float)rint((double)(g->top_world + 656.0f));
    float x1 = (float)rint((double)(g->right_world - (float)g->screen_width - 672.0f));
    float y1 = (float)rint((double)(g->bottom_world - (float)g->screen_height - 672.0f));
    if (g->screen_position.x > x1) g->screen_position.x = x1;
    if (g->screen_position.x < x0) g->screen_position.x = x0;
    if (g->screen_position.y > y1) g->screen_position.y = y1;
    if (g->screen_position.y < y0) g->screen_position.y = y0;
}

/* Main.DoDraw_UpdateCameraPosition Main.cs:54222-54520. The drone camera,
 * golf ball tracking and gamepad zoom arms are UNIMPLEMENTED (none is
 * reachable on a mouse client without those items); mod hooks are none.
 * Camera modifiers (screen shake) apply at Main.cs:54514. */
static int update_camera(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    tr_tick_player_t *p = &sim->players[g->my_player];
    tr_tick_vec2_t value = g->screen_position;
    float v3x = 0.f, v3y = 0.f, num4 = 36.0f;
    int flag = 0;
    float v2x, v2y, num14, value3;

    if (g->game_menu || g->net_mode == 2)
        return TR_TICK_OK;
    if (g->camera_x != 0.f && !p->pulley)
        g->camera_x = 0.f;
    if (g->camera_x > 0.f) {
        g->camera_x -= 1.f;
        if (g->camera_x < 0.f)
            g->camera_x = 0.f;
    }
    if (g->camera_x < 0.f) {
        g->camera_x += 1.f;
        if (g->camera_x > 0.f)
            g->camera_x = 0.f;
    }
    g->screen_position.x = p->position.x + (float)p->width * 0.5f
                           - (float)(g->screen_width / 2) * 1.0f + g->camera_x;
    g->screen_position.y = p->position.y + (float)p->height - 21.0f
                           - (float)(g->screen_height / 2) * 1.0f + p->gfx_off_y;
    if (!p->dead) {
        if ((p->no_throw <= 0 && !p->last_mouse_interface)
            || !(g->current_pan.x == 0.f && g->current_pan.y == 0.f)) {
            int32_t type = p->selected_item >= 0 && p->selected_item < 59
                               ? p->inventory[p->selected_item].type : 0;
            int32_t mx = g->mouse_x, my = g->mouse_y;
            float zoom = -1.f;
            if (mx > g->screen_width) mx = g->screen_width;
            if (mx < 0) mx = 0;
            if (my > g->screen_height) my = g->screen_height;
            if (my < 0) my = 0;
            if (type == 1254 && p->scope && g->mouse_right)
                zoom = 1.0f / 1.25f;
            else if (type == 1254 && g->mouse_right)
                zoom = 1.0f / 1.5f;
            else if (type == 1299 && p->selected_item != 58)
                zoom = 1.0f / 1.5f;
            else if (p->scope && g->mouse_right)
                zoom = 1.0f / 2.0f;
            if (zoom != -1.f) {
                v3x = (float)(mx - g->screen_width / 2) * zoom;
                v3y = (float)(my - g->screen_height / 2) * zoom;
                flag = 1;
            }
        }
    }
    v2x = v3x - g->current_pan.x;
    v2y = v3y - g->current_pan.y;
    num14 = vec_len(v2x, v2y);
    /* amount 1 (num2 = num3 = 0): SmoothStep(0, num14, 1) = num14. */
    value3 = clamp_f32(num14, 0.f, num4);
    if (v3x == 0.f && v3y == 0.f && !flag) {
        float n18 = fabsf(v2x), n19 = fabsf(v2y);
        if (n18 >= (float)(g->screen_width / 2) || n19 >= (float)(g->screen_height / 2)) {
            g->render_now = 1;
            g->current_pan.x *= 0.9f;
            g->current_pan.y *= 0.9f;
            if (sim->client.camera_pan_black)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED camera pan black transition Main.cs:54480");
        } else if (value3 > 0.0001f) {
            float inv = 1.0f / vec_len(v2x, v2y);
            g->current_pan.x += v2x * inv * value3;
            g->current_pan.y += v2y * inv * value3;
        }
    } else if (value3 > 0.0001f) {
        float inv = 1.0f / vec_len(v2x, v2y);
        g->current_pan.x += v2x * inv * value3;
        g->current_pan.y += v2y * inv * value3;
    }
    g->screen_position.x += g->current_pan.x;
    g->screen_position.y += g->current_pan.y * p->grav_dir;
    if (g->camera_lerp > 0.f) {
        float dx = value.x - g->screen_position.x, dy = value.y - g->screen_position.y;
        if (vec_len(dx, dy) - vec_len(p->velocity.x, p->velocity.y) < 0.25f) {
            g->camera_lerp = 0.f;
            g->camera_game_pad_lerp = 0;
        } else {
            g->screen_position.x = value.x + (g->screen_position.x - value.x) * g->camera_lerp;
            g->screen_position.y = value.y + (g->screen_position.y - value.y) * g->camera_lerp;
        }
    }
    /* Main.cs:54514. */
    apply_camera_modifiers(sim);
    g->screen_position.x = (float)tr_f32_to_i32(g->screen_position.x);
    g->screen_position.y = (float)tr_f32_to_i32(g->screen_position.y);
    clamp_screen(g);
    return TR_TICK_OK;
}

/* The frame between two world updates ---------------------------------------- */

static int client_frame_before_tick_inner(tr_tick_sim_t *sim, int32_t tick)
{
    tr_tick_world_t *g = &sim->world;
    tr_tick_player_t *p;
    int rc;
    (void)tick;

    p = &sim->players[g->my_player];
    /* The draw of the previous frame (Main.DoDraw), in its order. */
    /* Strip 0091: the mouse-interface handoff, Main.cs:53436-53439. */
    p->last_mouse_interface = p->mouse_interface;
    p->mouse_interface = 0;
    /* Strip 0087: the map timer, Main.cs:53442-53446. */
    if (g->map_time > 0)
        g->map_time--;
    if (g->game_menu)
        g->map_time = g->map_time_max;
    rc = update_camera(sim);
    if (rc != TR_TICK_OK)
        return rc;
    /* Strip 0107: CheckMonoliths, Main.cs:53455 (off until 0107 is live). */
    if (sim->client_skies) {
        tr_scene_env_t menv;
        (void)tr_scene_env_get(sim, &menv);
        tr_client_skies_check_monoliths(sim, menv.active_monolith_type);
    }
    /* WaterfallManager.FindWaterfalls, Main.cs:53462 (off until strip 0108).
     * Presentation only (lights, cosmetic-stream dust): skipped on the RL
     * fast path. */
    rc = sim->rl_skip_light ? TR_TICK_OK : tr_waterfall_find(sim);
    if (rc != TR_TICK_OK)
        return rc;
    if (g->render_now) {
        /* Main.cs:53459-53465: the lights twice over the last area. */
        g->screen_last_position = g->screen_position;
        g->render_now = 0;
        g->render_count = 99;
        rc = tr_client_light_tiles(sim);
        if (rc == TR_TICK_OK)
            rc = tr_client_light_tiles(sim);
        if (rc != TR_TICK_OK)
            return rc;
        /* Strip 0090: RenderWater Main.cs:53478. */
        render_water_style(sim);
        /* Strip 0087: Main.cs:53481. */
        g->render_count = 99;
    } else if (g->render_count == 1) {
        /* Strip 0090: RenderWater Main.cs:53510-53514. */
        render_water_style(sim);
    }
    /* Strip 0087: DoDraw's cloudAlpha fade, Main.cs:53599-53621 (a
     * dedicated server sets cloudAlpha = maxRaining in DoUpdate instead). */
    {
        float num4 = 0.0005f * (float)g->desired_world_events_update_rate;
        if (g->game_menu)
            num4 *= 20.f;
        if (g->raining) {
            if (g->cloud_alpha > g->max_raining) {
                g->cloud_alpha -= num4;
                if (g->cloud_alpha < g->max_raining)
                    g->cloud_alpha = g->max_raining;
            } else if (g->cloud_alpha < g->max_raining) {
                g->cloud_alpha += num4;
                if (g->cloud_alpha > g->max_raining)
                    g->cloud_alpha = g->max_raining;
            }
        } else {
            g->cloud_alpha -= num4;
            if (g->cloud_alpha < 0.f)
                g->cloud_alpha = 0.f;
        }
    }
    /* Strip 0089: Main.tileColor (sunlight for the light scan) and atmo. */
    rc = sky_colors(sim);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_client_frame_draw_bg(sim);
    if (rc != TR_TICK_OK)
        return rc;
    /* DoLightTiles Main.cs:55527-55532. */
    area_to_light(sim);
    rc = tr_client_light_tiles(sim);
    if (rc != TR_TICK_OK)
        return rc;
    /* DoDraw_Waterfalls, Main.cs:54961 (off until strip 0108). */
    rc = sim->rl_skip_light ? TR_TICK_OK : tr_waterfall_draw(sim);
    if (rc != TR_TICK_OK)
        return rc;
    /* Strip 0125: DoDraw's draw-time state writes, Main.cs:53871-53895
     * (off unless sim->draw_writes_0125). */
    rc = tr_tick_draw_writes(sim);
    if (rc != TR_TICK_OK)
        return rc;
    /* Strip 0091: Main.cs:53886. */
    g->has_interactible_object_that_is_not_a_tile = 0;
    /* Strip 0090: the soul/heart glow pulse, Main.cs:53903-53914. */
    if (!g->game_paused) {
        g->ess_scale += (float)g->ess_dir * 0.01f;
        if (g->ess_scale > 1.0f) {
            g->ess_dir = -1;
            g->ess_scale = 1.0f;
        }
        if ((double)g->ess_scale < 0.7) {
            g->ess_dir = 1;
            g->ess_scale = 0.7f;
        }
    }
    /* DrawItems, DrawRain, DrawGore, then DrawDust, Main.cs:53916-53932:
     * the dust deactivations (strip 0125, off until it is live). */
    rc = tr_world_draw_dust_kill(sim);
    if (rc != TR_TICK_OK)
        return rc;
    /* DrawInterface_41_InterfaceLogic4 Main.cs:38450-38457. */
    g->npc_chat_release = g->mouse_right ? 0 : 1;
    g->cursor_override = -1;
    /* Main.cs:54081-54111. */
    g->mouse_left_release = g->mouse_left ? 0 : 1;
    g->mouse_right_release = g->mouse_right ? 0 : 1;
    g->mouse_middle_release = g->mouse_middle ? 0 : 1;
    g->mouse_x_button1_release = g->mouse_x_button1 ? 0 : 1;
    g->mouse_x_button2_release = g->mouse_x_button2 ? 0 : 1;
    if (!sim->client.trigger_mouse_right && !sim->client.trigger_mouse_left
        && !g->prevent_stack_split_reset)
        g->stack_split = 0;
    if (g->stack_split > 0)
        g->stack_split--;
    /* Strip 0087: the black fade decays once per draw, Main.cs:54047-54055. */
    if (!g->hide_ui && g->black_fade_in > 0)
        g->black_fade_in -= 25;

    /* Main.DoUpdate, the client part, in its order. */
    /* Strip 0090: DoUpdate's hourly clock, Main.cs:14448-14449: tick k runs at
     * k * 166667 GameTime ticks; TimeSpan.TotalSeconds is ticks / 1e7. */
    sim->client.frame_clock += 166667;
    if (!g->global_timer_paused)
        g->global_time_wrapped_hourly = (float)fmod((double)sim->client.frame_clock / 10000000.0, 3600.0);
    /* MouseOversTryToClear Main.cs:14473 -> MouseOversClear 39863-39870. */
    p->cursor_item_icon_enabled = 0;
    p->cursor_item_icon_id = 0;
    /* "" once: interning every tick filled the string pool (tick 5622 of a
     * day tape). */
    if ((p->cursor_item_icon_text < 0 || p->cursor_item_icon_text >= sim->str_n
         || sim->str_len[p->cursor_item_icon_text] != 0)
        && tr_tick_sim_intern(sim, "", 0, &p->cursor_item_icon_text) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "client frame: intern cursor text");
    p->cursor_item_icon_push = 0;
    g->sign_hover = -1;
    /* UpdateWorldPreparationState Main.cs:3502 (netMode 0: Ready). */
    g->world_preparation_state = 2;
    /* Main.cs:14452. */
    if (g->player_block_interaction_with_projectiles > 0 && !g->mouse_right && g->mouse_right_release)
        g->player_block_interaction_with_projectiles--;
    /* The quality-1 block: gfxQuality and maxDustToDraw here; the liquid
     * settings and goreTime are in the world lane's hook. */
    g->gfx_quality = 1.0f;
    g->max_dust_to_draw = 6000;
    /* Strip 0104: a focused client window; DoUpdate copies Game.IsActive to
     * hasFocus (Main.cs:14709). */
    g->has_focus = 1;
    /* Strip 0107: SkyManager.Instance.Update, Main.cs:14745. The fades only
     * feed Main.tileColor, which only the light scan reads. */
    if (!sim->rl_skip_light)
        tr_client_skies_update(sim);
    /* MoonlordDeathDrama.Update, Main.cs:14750 (strip 0104, critters lane). */
    {
        int drc = tr_moonlord_death_drama_update(sim);
        if (drc != TR_TICK_OK)
            return drc;
    }
    /* Strip 0089: Main.cs:14751-14753. */
    animate_colors(sim);
    /* Strip 0091: DoUpdate_AnimateVisualPlayerAura, Main.cs:16638-16652. */
    if (g->g_fade_dir == 1) {
        g->g_fader += 0.1f;
        g->g_fade = (uint8_t)(int32_t)g->g_fader;
        if (g->g_fade > 150)
            g->g_fade_dir = 0;
    } else {
        g->g_fader -= 0.1f;
        g->g_fade = (uint8_t)(int32_t)g->g_fader;
        if (g->g_fade < 100)
            g->g_fade_dir = 1;
    }
    /* Main.cs:14756-14758 on the animation stream. */
    animate_walls(g);
    animate_tiles(g, &sim->client.anim);
    /* Strip 0091: the visual-effects clock, Main.cs:14769-14770. */
    g->time_for_visual_effects += 1.0;
    if (g->time_for_visual_effects >= 216000.0)
        g->time_for_visual_effects = 0.0;
    if (sim->profile) {
        uint64_t prof_ws_t0 = tr_tick_profile_now_ns();
        rc = tr_client_frame_world_steps(sim);
        sim->profile->time_weather_ns += tr_tick_profile_now_ns() - prof_ws_t0;
    } else {
        rc = tr_client_frame_world_steps(sim);
    }
    if (rc != TR_TICK_OK)
        return rc;
    /* UnpausedUpdateSeed (Main.cs:14834) is outside the schema and drives
     * presentation only. */
    return TR_TICK_OK;
}

int tr_client_frame_before_tick(tr_tick_sim_t *sim, int32_t tick)
{
    int rc;
    tr_tick_profile_t *prof;
    uint64_t prof_t0 = 0;
    uint64_t prof_tw_before = 0;

    if (!sim || !sim->client.on)
        return TR_TICK_OK;
    prof = sim->profile;
    if (prof) {
        prof_tw_before = prof->time_weather_ns;
        prof_t0 = tr_tick_profile_now_ns();
    }
    rc = client_frame_before_tick_inner(sim, tick);
    if (prof) {
        uint64_t prof_dt = tr_tick_profile_now_ns() - prof_t0;
        uint64_t prof_tw_dt = prof->time_weather_ns - prof_tw_before;
        prof->client_frame_ns += (prof_dt > prof_tw_dt) ? (prof_dt - prof_tw_dt) : 0;
        prof->total_ns += prof_dt;
    }
    return rc;
}

void tr_client_frame_after_action(tr_tick_sim_t *sim, int mouse_left_trigger,
                                  int mouse_right_trigger)
{
    tr_tick_world_t *g = &sim->world;
    if (!sim->client.on)
        return;
    g->mouse_x -= tr_f32_to_i32(g->screen_position.x);
    g->mouse_y -= tr_f32_to_i32(g->screen_position.y);
    sim->client.trigger_mouse_left = mouse_left_trigger;
    sim->client.trigger_mouse_right = mouse_right_trigger;
}

/* ParticleRenderer / RandomizedFrameParticle ------------------------------- */

static int add_randomized_frame_particle(tr_tick_sim_t *sim, int32_t anim_frames,
                                         int32_t frames_per_anim, float time_to_live)
{
    tr_client_rand_frame_particle_t *ps;
    size_t cap;

    /* RandomizedFrameParticle.SetTypeInfo -> RandomizeFrame
     * (Graphics/Renderers/RandomizedFrameParticle.cs:30-42). */
    if (anim_frames > 0)
        (void)tr_rng_next_max(&sim->main_rand, anim_frames, 40u);

    ps = (tr_client_rand_frame_particle_t *)sim->pool_ptr[TR_CLIENT_POOL_PARTICLES];
    cap = ps ? sim->pool_size[TR_CLIENT_POOL_PARTICLES] / sizeof(*ps) : 0;
    if ((size_t)sim->client.particle_over_count >= cap) {
        size_t new_cap = cap ? cap * 2u : (size_t)TR_CLIENT_PARTICLES_INIT;
        if (new_cap <= (size_t)sim->client.particle_over_count
            || new_cap > (size_t)INT32_MAX / sizeof(*ps))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "particle_over capacity overflow (%d)",
                                    (int)sim->client.particle_over_count);
        ps = (tr_client_rand_frame_particle_t *)tr_tick_sim_pool_grow(
            sim, TR_CLIENT_POOL_PARTICLES, new_cap * sizeof(*ps));
        if (!ps)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "out of memory growing particle_over to %zu", new_cap);
    }
    ps[sim->client.particle_over_count].anim_frames = anim_frames;
    ps[sim->client.particle_over_count].frames_per_anim = frames_per_anim;
    ps[sim->client.particle_over_count].frames_counted = 0;
    ps[sim->client.particle_over_count].time_to_live = time_to_live;
    ps[sim->client.particle_over_count].time_since_spawn = 0.0f;
    ps[sim->client.particle_over_count].should_remove = 0;
    sim->client.particle_over_count++;
    return TR_TICK_OK;
}

void tr_client_update_particle_systems(tr_tick_sim_t *sim)
{
    tr_client_rand_frame_particle_t *ps;
    int32_t i = 0;

    /* Main.UpdateParticleSystems (Main.cs:3490-3494, 15227-15228),
     * ParticleRenderer.Update (ParticleRenderer.cs:25-39),
     * RandomizedFrameParticle.Update (RandomizedFrameParticle.cs:44-55). */
    if (!sim || !sim->client.on || sim->client.particle_over_count <= 0)
        return;
    ps = (tr_client_rand_frame_particle_t *)sim->pool_ptr[TR_CLIENT_POOL_PARTICLES];
    if (!ps)
        return;
    while (i < sim->client.particle_over_count) {
        if (ps[i].should_remove) {
            int32_t tail = sim->client.particle_over_count - i - 1;
            if (tail > 0)
                memmove(&ps[i], &ps[i + 1], (size_t)tail * sizeof(*ps));
            sim->client.particle_over_count--;
            continue;
        }
        ps[i].time_since_spawn += 1.0f;
        if (ps[i].time_since_spawn >= ps[i].time_to_live)
            ps[i].should_remove = 1;
        if (++ps[i].frames_counted >= ps[i].frames_per_anim) {
            ps[i].frames_counted = 0;
            if (ps[i].anim_frames > 0)
                (void)tr_rng_next_max(&sim->main_rand, ps[i].anim_frames, 40u);
        }
        i++;
    }
}

static int spawn_black_lightning_loop(tr_tick_sim_t *sim, float num2,
                                      uint32_t site_dir, uint32_t site_spd,
                                      uint32_t site_circ, uint32_t site_lerp,
                                      uint32_t site_tint, uint32_t site_tint1,
                                      uint32_t site_tint2)
{
    float num5;

    /* ParticleOrchestrator.Spawn_BlackLightningSmall / Spawn_BlackLightningHit
     * per-particle loop (ParticleOrchestrator.cs:1273-1298, 1311-1336).
     * Main.projFrames[916] = 6 (Main.cs:7714). */
    for (num5 = 0.0f; num5 < 1.0f; num5 += 1.0f / num2) {
        int32_t pick;
        int rc;

        /* NextFloatDirection (Utils.cs:756): 1 NextDouble. */
        (void)tr_rng_next_double(&sim->main_rand, site_dir);
        /* NextFloat (Utils.cs:754): 1 NextDouble. */
        (void)tr_rng_next_double(&sim->main_rand, site_spd);
        /* NextVector2Circular (Utils.cs:763): NextVector2Unit (NextFloat) + NextFloat. */
        (void)tr_rng_next_double(&sim->main_rand, site_circ);
        (void)tr_rng_next_double(&sim->main_rand, site_circ);
        /* Color.Lerp(Color.Lerp(..., NextFloat*0.5f), ..., NextFloat*0.6f). */
        (void)tr_rng_next_double(&sim->main_rand, site_lerp);
        (void)tr_rng_next_double(&sim->main_rand, site_lerp);
        pick = tr_rng_next_max(&sim->main_rand, 4, site_tint);
        if (pick == 1)
            (void)tr_rng_next_double(&sim->main_rand, site_tint1);
        if (pick == 2)
            (void)tr_rng_next_double(&sim->main_rand, site_tint2);
        rc = add_randomized_frame_particle(sim, 6, 2, 24.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_client_spawn_black_lightning_small(tr_tick_sim_t *sim)
{
    float num2;

    /* ParticleOrchestrator.SpawnParticlesDirect (ParticleOrchestrator.cs:59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    /* ParticleOrchestrator.Spawn_BlackLightningSmall
     * (GameContent/Drawing/ParticleOrchestrator.cs:1263-1299). */
    (void)tr_rng_next_double(&sim->main_rand, 1265u);
    num2 = (float)tr_rng_next_range(&sim->main_rand, 1, 3, 1266u);
    /* Dedicated-server single-phase fixtures run without Main.instance, so
     * Main.instance.LoadProjectile(916) at ParticleOrchestrator.cs:1269
     * NREs before the loop. Client-faithful full mode (sim->client.on) has
     * Main.instance and executes the full per-particle loop. */
    if (!sim->client.on)
        return TR_TICK_OK;
    return spawn_black_lightning_loop(sim, num2, 1274u, 1275u, 1276u, 1277u,
                                      1279u, 1281u, 1284u);
}

int tr_client_spawn_black_lightning_hit(tr_tick_sim_t *sim)
{
    /* ParticleOrchestrator.SpawnParticlesDirect (ParticleOrchestrator.cs:59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    /* ParticleOrchestrator.Spawn_BlackLightningHit
     * (GameContent/Drawing/ParticleOrchestrator.cs:1301-1337). */
    (void)tr_rng_next_double(&sim->main_rand, 1303u);
    if (!sim->client.on)
        return TR_TICK_OK;
    return spawn_black_lightning_loop(sim, 7.0f, 1312u, 1313u, 1314u, 1315u,
                                      1317u, 1319u, 1322u);
}
