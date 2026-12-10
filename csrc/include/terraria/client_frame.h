// Client-faithful full mode (oracle strip patch 0083): the parts of a real
// client's frame that the tape now runs around Main.DoUpdateInWorld.
//
// The oracle side is LuminiteClientFrame.cs (Start, BeforeTick). A tape run
// is in client mode when it is a full-mode tape whose captured identity says
// dedicated_server false: 0083 records full tapes as a single-player client
// (LuminiteTickTape PinTickIdentity Main.dedServ = !FullUpdate), while every
// earlier tape and every abort tape says true.
//
// Owned here: camera (Main.DoDraw_UpdateCameraPosition), the LightingEngine
// state counter and its call-count rules (SceneMetrics scan phase, minimap
// export bounds), draw-end flags, the cosmetic, animation and wind random
// streams, tile and wall animation, the client update clears, and the
// restore steps. Weather, updateCloudLayer, the liquid settings and goreTime
// are the world lane's: tr_client_frame_world_steps is their hook.

#ifndef TERRARIA_CLIENT_FRAME_H
#define TERRARIA_CLIENT_FRAME_H

#include <stdint.h>

#include "terraria/rng_stream.h"

/* LuminiteClientFrame.cs seeds. */
enum {
    TR_CLIENT_COSMETIC_SEED = 0x4C554D43,
    TR_CLIENT_ANIM_SEED = 0x4C554D41,
    TR_CLIENT_WIND_SEED = 0x4C554D57,
    TR_CLIENT_LOAD_SEED = 0x4C554D4C,
    TR_CLIENT_SCREEN_WIDTH = 1152,
    TR_CLIENT_SCREEN_HEIGHT = 864
};

/* LightingEngine.EngineState (LightingEngine.cs:12). */
enum {
    TR_LIGHT_MINIMAP_UPDATE = 0,
    TR_LIGHT_EXPORT_METRICS = 1,
    TR_LIGHT_SCAN = 2,
    TR_LIGHT_BLUR = 3
};

/* Per-sim pool id in the 56-63 client-world range (tick_sim.h) for
 * Main.ParticleSystem_World_OverPlayers RandomizedFrameParticle entries
 * (Main.cs:2356, ParticleRenderer.cs:8, RandomizedFrameParticle.cs:6-55). */
enum {
    TR_CLIENT_POOL_PARTICLES = 57,
    TR_CLIENT_PARTICLES_INIT = 64
};

/* RandomizedFrameParticle state needed for Main.rand parity
 * (Graphics/Renderers/RandomizedFrameParticle.cs:6-55). */
typedef struct {
    int32_t anim_frames;
    int32_t frames_per_anim;
    int32_t frames_counted;
    float time_to_live;
    float time_since_spawn;
    int8_t should_remove;
} tr_client_rand_frame_particle_t;

typedef struct {
    int32_t x, y, w, h;
} tr_client_rect_t;

typedef struct {
    /* 1 for a 0083 full-mode run (see the header comment). */
    int on;
    /* Main.rand is the world stream; these are the client-only ones. */
    tr_rng_stream_t cosmetic;
    tr_rng_stream_t anim;
    tr_rng_stream_t wind;
    /* LightingEngine._state and its processed areas (not in the schema). */
    int32_t light_state;
    tr_client_rect_t active_area;
    tr_client_rect_t working_area;
    /* Main.firstTileX/lastTileX/firstTileY/lastTileY (instance fields). */
    int32_t first_tile_x, last_tile_x, first_tile_y, last_tile_y;
    /* Main._cameraPanHasBlackTransition (private static). */
    int camera_pan_black;
    /* PlayerInput.Triggers.Current.MouseLeft/MouseRight from the last tape
     * line (stackSplit reset, Main.cs:54106). */
    int trigger_mouse_left;
    int trigger_mouse_right;
    /* Main.cloudBGActive / cloudBGAlpha: game state outside the schema
     * (updateCloudLayer, rain roll Main.cs:56207, NPC.cs:62925). */
    float cloud_bg_active;
    float cloud_bg_alpha;
    /* Main._partialWorldEventUpdates (instance field, Main.TML.cs:51). */
    double partial_world_event_updates;
    /* Main.instance.CameraModifiers (CameraModifierStack.cs): punch
     * modifiers only (PunchCameraModifier.cs). uid 0 is null. */
    struct {
        float start_x, start_y, dir_x, dir_y;
        float strength, cycles, falloff;
        int32_t frames, lasted, uid, finished;
    } cam_mod[16];
    int32_t cam_mod_count;
    /* Strip 0090: the frame clock (GameTime ticks since the tape start) and
     * Main.instantBGTransitionCounter (outside the schema). */
    int64_t frame_clock;
    int32_t instant_bg_counter;
    /* Main.DiscoStyle (an instance field; 0 at the tape start under strip 0089). */
    int32_t disco_style;
    /* Live RandomizedFrameParticle entries in sim->pool_ptr[TR_CLIENT_POOL_PARTICLES]
     * (Main.ParticleSystem_World_OverPlayers, Main.cs:2356, 3490-3494). */
    int32_t particle_over_count;
} tr_client_frame_t;

struct tr_tick_sim;
struct tr_tick_action;

/* Main.instance.CameraModifiers.Add(new PunchCameraModifier(...)).
 * CameraModifierStack.cs 10-26; uid 0 means no UniqueIdentity. */
int tr_client_camera_punch(struct tr_tick_sim *sim, float start_x, float start_y,
                           float dir_x, float dir_y, float strength, float cycles,
                           int32_t frames, float falloff, int32_t uid);
enum { TR_CAM_UID_DEERCLOPS = 1 };

/* LuminiteClientFrame.Start: after the restore, before the tick-0 capture. */
int tr_client_frame_start(struct tr_tick_sim *sim);

/* LuminiteClientFrame.BeforeTick: before the tape line of tick `tick`. */
int tr_client_frame_before_tick(struct tr_tick_sim *sim, int32_t tick);
/* The waterfall walk (src/tick/waterfall.c), behind sim->waterfall_lights:
 * FindWaterfalls (DoDraw, Main.cs:53462), the light-only DrawWaterfall passes
 * (DoDraw_Waterfalls, Main.cs:54961) and the start state. */
int tr_waterfall_find(struct tr_tick_sim *sim);
int tr_waterfall_draw(struct tr_tick_sim *sim);
void tr_waterfall_reset(struct tr_tick_sim *sim);

/* LuminiteTickTape.ApplyAction under 0083: mouse = target - screenPosition;
 * remembers the triggers for the next draw's stackSplit rule. */
void tr_client_frame_after_action(struct tr_tick_sim *sim, int mouse_left_trigger,
                                  int mouse_right_trigger);

/* Lighting.LightTiles (Lighting.cs:87): one LightingEngine.ProcessArea call
 * over the current light area. The world lane's UpdateWeather lightning arms
 * (Main.cs:51024-51030) call it too. */
int tr_client_light_tiles(struct tr_tick_sim *sim);

/* Main.ResetWindCounter (Main.cs:50971) as patched by 0083: the FastRandom
 * seed comes from the wind stream. */
void tr_client_reset_wind_counter(struct tr_tick_sim *sim, int reset_extreme);

/* World lane hook, between the animations and UnpausedUpdateSeed:
 * UpdateWindyDayState, updateCloudLayer, UpdateWeather (Main.cs:14786-14831)
 * and the quality-1 liquid settings and goreTime (14655-14684). A stub until
 * the world lane lands it (src/tick/client_frame_world.c). */
int tr_client_frame_world_steps(struct tr_tick_sim *sim);

/* The first draw's cloud reset (DrawBG Main.cs:55582-55585 ->
 * Cloud.resetClouds, Cloud.cs:29): world lane hook, called from the draw. */
/* Main.GetPreferredBGStyleForPlayer (strip 0090). */
int32_t tr_client_preferred_bg_style(struct tr_tick_sim *sim);
int tr_client_frame_draw_bg(struct tr_tick_sim *sim);

/* Main.UpdateParticleSystems (Main.cs:3490-3494, 15227-15228;
 * ParticleRenderer.cs:25-39; RandomizedFrameParticle.cs:44-55). */
void tr_client_update_particle_systems(struct tr_tick_sim *sim);

/* ParticleOrchestrator.Spawn_BlackLightningSmall / Spawn_BlackLightningHit
 * (GameContent/Drawing/ParticleOrchestrator.cs:59, 1263-1337;
 * Graphics/Renderers/RandomizedFrameParticle.cs:30-42). */
int tr_client_spawn_black_lightning_small(struct tr_tick_sim *sim);
int tr_client_spawn_black_lightning_hit(struct tr_tick_sim *sim);

#endif
