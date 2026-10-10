/* The client's real skies under oracle strip 0107 (LuminiteClientFrame binds
 * MoonLordSky, the four pillar skies and their monolith twins, and
 * CreditsRollSky; GameContent/Skies and Graphics/Effects/SkyManager.cs):
 *  - activation: Player.UpdateBiomes's ManageSpecialBiomeVisuals for the
 *    pillar zones and Moon Lord (Player.cs 14188-14192, 14392-14399) and
 *    DoDraw's CheckMonoliths (Main.cs 53289-53320);
 *  - SkyManager.Update (Main.cs 14745), worldEventUpdates times: fades, and
 *    inactive skies leave the active list;
 *  - SkyManager.ProcessTileColor at the end of ApplyColorOfTheSkiesToTiles
 *    (Main.cs 54850): each active sky's OnTileColor in list order.
 * The skies' own UnifiedRandom (pillar meteors) feeds only drawing. Behind
 * sim->client_skies (tick_tape default on since 0107 is live). */

#include "terraria/client_frame.h"
#include "terraria/numeric.h"
#include "terraria/tick_sim.h"

#include <math.h>
#include <string.h>

enum {
    SKY_MOONLORD = 0, SKY_MONO_MOONLORD = 1,
    SKY_NEBULA = 2, SKY_MONO_NEBULA = 3,
    SKY_SOLAR = 4, SKY_MONO_SOLAR = 5,
    SKY_STARDUST = 6, SKY_MONO_STARDUST = 7,
    SKY_VORTEX = 8, SKY_MONO_VORTEX = 9,
    SKY_COUNT = 10
};

void tr_client_skies_reset(tr_tick_sim_t *sim)
{
    memset(&sim->skies, 0, sizeof(sim->skies));
    sim->skies.ml_index[0] = sim->skies.ml_index[1] = -1;
}

/* CustomSky.IsActive for all ten: _isActive, or still fading out. */
static int sky_is_active(const tr_tick_sim_t *sim, int id)
{
    return sim->skies.active[id] || sim->skies.fade[id] > 0.001f;
}

static void order_remove(tr_tick_sim_t *sim, int id)
{
    int32_t i, j = 0;
    for (i = 0; i < sim->skies.order_n; i++)
        if (sim->skies.order[i] != id)
            sim->skies.order[j++] = sim->skies.order[i];
    sim->skies.order_n = j;
}

/* SkyManager.Activate: OnActivate (remove, AddLast), then sky.Activate. */
static void sky_activate(tr_tick_sim_t *sim, int id)
{
    order_remove(sim, id);
    sim->skies.order[sim->skies.order_n++] = (int8_t)id;
    sim->skies.active[id] = 1;
    if (id == SKY_MOONLORD)
        sim->skies.fade[id] = 1.0f;    /* MoonLordSky(forPlayer: false) */
    else
        sim->skies.fade[id] = 0.002f;  /* forPlayer Moon Lord and the pillar skies */
}

/* SkyManager.Deactivate: OnDeactivate is a no-op; sky.Deactivate. */
static void sky_deactivate(tr_tick_sim_t *sim, int id)
{
    sim->skies.active[id] = 0;
    if (id == SKY_MOONLORD)
        sim->skies.fade[id] = 0.0f;
}

/* Player.ManageSpecialBiomeVisuals, the SkyManager part (Player.cs 14394-14399). */
static void manage(tr_tick_sim_t *sim, int id, int in_zone)
{
    if (in_zone != sky_is_active(sim, id)) {
        if (in_zone)
            sky_activate(sim, id);
        else
            sky_deactivate(sim, id);
    }
}

static int bit(const tr_tick_bits_byte_t *b, int k)
{
    return (b->value >> k) & 1;
}

static int any_npc(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    return 0;
}

void tr_client_skies_update_biomes(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    if (!sim->client_skies || !sim->client.on)
        return;
    /* zone2 bits: 4 Stardust, 3 Nebula, 2 Vortex, 1 Solar. */
    manage(sim, SKY_STARDUST, bit(&p->zone2, 4));
    manage(sim, SKY_NEBULA, bit(&p->zone2, 3));
    manage(sim, SKY_VORTEX, bit(&p->zone2, 2));
    manage(sim, SKY_SOLAR, bit(&p->zone2, 1));
    manage(sim, SKY_MOONLORD, any_npc(sim, 398));
}

void tr_client_skies_check_monoliths(tr_tick_sim_t *sim, int32_t active_monolith_type)
{
    /* Main.CheckMonoliths Main.cs 53289-53320; MonolithSkyNames 2528-2534. */
    static const int k_mono[5] = { SKY_MONO_VORTEX, SKY_MONO_NEBULA, SKY_MONO_STARDUST,
                                   SKY_MONO_SOLAR, SKY_MONO_MOONLORD };
    const tr_tick_player_t *p;
    int tower, i;
    if (!sim->client_skies || !sim->client.on || sim->world.ded_serv)
        return;
    p = &sim->players[sim->world.my_player];
    tower = bit(&p->zone2, 2) || bit(&p->zone2, 3) || bit(&p->zone2, 4) || bit(&p->zone2, 1);
    for (i = 0; i < 5; i++) {
        int on = !tower && i == active_monolith_type;
        if ((i == 0 && p->vortex_monolith_shader) || (i == 1 && p->nebula_monolith_shader)
            || (i == 2 && p->stardust_monolith_shader) || (i == 3 && p->solar_monolith_shader)
            || (i == 4 && p->moon_lord_monolith_shader))
            on = 1;
        if (on) {
            if (!sky_is_active(sim, k_mono[i]))
                sky_activate(sim, k_mono[i]);
        } else if (sky_is_active(sim, k_mono[i])) {
            sky_deactivate(sim, k_mono[i]);
        }
    }
}

void tr_client_skies_update(tr_tick_sim_t *sim)
{
    /* SkyManager.Update SkyManager.cs: worldEventUpdates passes over the
     * active list; Update, then drop the sky when no longer active. */
    int32_t pass, i;
    if (!sim->client_skies || !sim->client.on)
        return;
    for (pass = 0; pass < sim->world.world_event_updates; pass++) {
        int32_t j = 0;
        for (i = 0; i < sim->skies.order_n; i++) {
            int id = sim->skies.order[i];
            if (id != SKY_MOONLORD) {
                /* forPlayer MoonLordSky and the pillar skies fade by 0.01. */
                if (sim->skies.active[id])
                    sim->skies.fade[id] = fminf(1.0f, 0.01f + sim->skies.fade[id]);
                else
                    sim->skies.fade[id] = fmaxf(0.0f, sim->skies.fade[id] - 0.01f);
            }
            if (sky_is_active(sim, id))
                sim->skies.order[j++] = (int8_t)id;
        }
        sim->skies.order_n = j;
    }
}

/* Color(Vector4): each channel (byte)Clamp(v * 255, 0, 255) (FNA Color.cs 1576). */
static uint8_t to_byte(float v)
{
    float x = v * 255.0f;
    if (x < 0.0f) x = 0.0f;
    if (x > 255.0f) x = 255.0f;
    return (uint8_t)x;
}

static float lerpf(float a, float b, float t)
{
    return a + (b - a) * t;
}

/* MoonLordSky.UpdateMoonLordIndex. */
static int ml_index(tr_tick_sim_t *sim, int which)
{
    int32_t k = sim->skies.ml_index[which], i;
    if (k >= 0 && k < TR_TICK_SIM_NPC_CAP && sim->npcs[k].active && sim->npcs[k].type == 398)
        return 1;
    k = -1;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == 398) {
            k = i;
            break;
        }
    }
    sim->skies.ml_index[which] = k;
    return k != -1;
}

static float ml_intensity(tr_tick_sim_t *sim, int id)
{
    const tr_tick_player_t *p;
    const tr_tick_npc_t *n;
    float dx, dy, x;
    int which = id == SKY_MOONLORD ? 0 : 1;
    if (id == SKY_MONO_MOONLORD)
        return sim->skies.fade[id];
    if (!ml_index(sim, which))
        return 0.0f;
    p = &sim->players[sim->world.my_player];
    n = &sim->npcs[sim->skies.ml_index[which]];
    dx = (p->position.x + (float)(p->width / 2)) - (n->position.x + (float)(n->width / 2));
    dy = (p->position.y + (float)(p->height / 2)) - (n->position.y + (float)(n->height / 2));
    x = (float)sqrt((double)(dx * dx + dy * dy));
    /* Utils.SmoothStep(3000, 6000, x): a clamped linear ramp (Utils.cs 64). */
    {
        float s = (x - 3000.0f) / (6000.0f - 3000.0f);
        if (s < 0.0f) s = 0.0f;
        if (s > 1.0f) s = 1.0f;
        return 1.0f - s;
    }
}

void tr_client_skies_process_tile_color(tr_tick_sim_t *sim, tr_tick_color_t *c)
{
    int32_t i;
    if (!sim->client_skies || !sim->client.on)
        return;
    for (i = 0; i < sim->skies.order_n; i++) {
        int id = sim->skies.order[i];
        float r = (float)c->r / 255.0f, g = (float)c->g / 255.0f;
        float b = (float)c->b / 255.0f, a = (float)c->a / 255.0f;
        if (id == SKY_MOONLORD || id == SKY_MONO_MOONLORD) {
            /* MoonLordSky.OnTileColor: Lerp((0.5, 0.8, 1, 1), in, 1 - intensity). */
            float t = 1.0f - ml_intensity(sim, id);
            c->r = to_byte(lerpf(0.5f, r, t));
            c->g = to_byte(lerpf(0.8f, g, t));
            c->b = to_byte(lerpf(1.0f, b, t));
            c->a = to_byte(lerpf(1.0f, a, t));
        } else {
            /* Pillar skies: Lerp(in, One, fade * 0.5). */
            float t = sim->skies.fade[id] * 0.5f;
            c->r = to_byte(lerpf(r, 1.0f, t));
            c->g = to_byte(lerpf(g, 1.0f, t));
            c->b = to_byte(lerpf(b, 1.0f, t));
            c->a = to_byte(lerpf(a, 1.0f, t));
        }
    }
}
