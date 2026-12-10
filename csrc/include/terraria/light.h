/* The 0083 client frame's light map: Terraria.Graphics.Light.LightingEngine
 * (Color mode), TileLightScanner and LightMap, as the oracle runs them under
 * strips 0088 (FastRandom seeds) and 0089 (single-threaded scan, light_log).
 *
 * The engine's 4-state cycle lives in client_frame.c (process_area); this
 * module does the Scan state (TileLightScanner.ExportTo into the working
 * map), the Blur state (UpdateLightDecay, ApplyPerFrameLights, LightMap.Blur,
 * Present) and the reads (GetColor, Brightness, GetSubLight). Per-frame
 * lights (Lighting.AddLight) collect between Blur states. */
#ifndef TERRARIA_LIGHT_H
#define TERRARIA_LIGHT_H

#include <stdint.h>
#include <stdio.h>

#include "terraria/fast_random.h"

/* Map capacity: the 1152x864 client screen lights a 131x113 area. */
enum {
    TR_LIGHT_CAP_W = 140,
    TR_LIGHT_CAP_H = 128,
    TR_LIGHT_CAP_CELLS = (TR_LIGHT_CAP_W + 1) * (TR_LIGHT_CAP_H + 1),
    /* Initial capacity for LightingEngine._perFrameLights (List<PerFrameLight>,
     * Graphics/Light/LightingEngine.cs L35). Backed by a growable per-sim pool
     * (TR_LIGHT_POOL_PER_FRAME in the 56-63 client-world range, tick_sim.h) so
     * it grows without a hard 4096 cap and stays arena/snapshot-safe. */
    TR_LIGHT_PER_FRAME_INIT = 4096,
    TR_LIGHT_POOL_PER_FRAME = 56
};

/* LightMaskMode (LightMaskMode.cs). */
enum { TR_LIGHT_MASK_NONE = 0, TR_LIGHT_MASK_SOLID = 1, TR_LIGHT_MASK_WATER = 2, TR_LIGHT_MASK_HONEY = 3 };

typedef struct {
    float x, y, z;
} tr_light_vec3_t;

/* LightingEngine.PerFrameLight (Graphics/Light/LightingEngine.cs L21-L31). */
typedef struct {
    int32_t x, y;
    tr_light_vec3_t c;
} tr_light_per_frame_t;

typedef struct {
    tr_light_vec3_t colors[TR_LIGHT_CAP_CELLS];
    uint8_t mask[TR_LIGHT_CAP_CELLS];
    int32_t width, height;
    int32_t non_visible_padding;
    float decay_air, decay_solid;
    tr_light_vec3_t decay_water, decay_honey;
    tr_fast_random_t random;
    /* Blur deferred until the map is read (tr_light_get_color, light log B):
     * blur_random is the map's random state the blur would have used; random
     * has already taken the blur's NextSeed. A scan or clear drops it. */
    int32_t blur_pending;
    tr_fast_random_t blur_random;
} tr_light_map_t;

typedef struct {
    /* LightingEngine._activeLightMap / _workingLightMap (swapped by Present). */
    tr_light_map_t maps[2];
    int32_t active;
    tr_fast_random_t scanner_random;
    /* Count of live entries in sim->pool_ptr[TR_LIGHT_POOL_PER_FRAME]
     * (LightingEngine._perFrameLights, Graphics/Light/LightingEngine.cs L35). */
    int32_t per_frame_count;
    /* Lighting.GlobalBrightness. */
    float global_brightness;
    /* light_log (tick_tape key): 0 off, 1 'B', 2 'S' 'P' 'B'. */
    int32_t log_level;
    FILE *log;
    int32_t log_tick;
    /* Scratch batching a map record's per-pixel colors into one fwrite
     * (grown on demand, freed in tr_light_log_close). */
    uint8_t *log_buf;
    size_t log_buf_cap;
} tr_light_t;

struct tr_tick_sim;

/* The FastRandom seeds strip 0088 applies after every tape restore. */
void tr_light_reset(struct tr_tick_sim *sim);
/* Lighting.Clear (LightingEngine.Clear). */
void tr_light_clear(struct tr_tick_sim *sim);
/* LightingEngine.ProcessScan with the inflated area (state Scan). */
int tr_light_scan(struct tr_tick_sim *sim, int32_t x, int32_t y, int32_t w, int32_t h);
/* LightingEngine.ProcessBlur + Present (state Blur). */
int tr_light_blur_present(struct tr_tick_sim *sim);
/* Lighting.UpdateGlobalBrightness (Lighting.LightTiles). */
void tr_light_update_global_brightness(struct tr_tick_sim *sim);
/* Lighting.AddLight(int, int, float, float, float): skipped while paused or
 * on a server; also only while the client frame runs. */
int tr_light_add(struct tr_tick_sim *sim, int32_t i, int32_t j, float r, float g, float b);
/* Lighting.AddLight(Vector2 position, float r, float g, float b). */
int tr_light_add_pos(struct tr_tick_sim *sim, float px, float py, float r, float g, float b);
/* Lighting.AddLight(entity.Center, r, g, b): Center = position + (w / 2,
 * h / 2) with int halves (Entity.cs). */
int tr_light_add_center(struct tr_tick_sim *sim, float px, float py, int32_t w, int32_t h,
                        float r, float g, float b);
/* Utils.PlotTileArea(px, py, DelegateMethods.SpreadLightOpen_StopForSolids)
 * with v2_1 = (px, py), f_1 = 4.5 (Utils.cs 1376, DelegateMethods.cs 587).
 * Defined in src/projectile/projectile_update.c. */
int tr_light_plot_spread_open(struct tr_tick_sim *sim, int32_t px, int32_t py, float r, float g,
                              float b);
/* Lighting.AddLight(int i, int j, int torchID, float lightAmount). */
int tr_light_add_torch(struct tr_tick_sim *sim, int32_t i, int32_t j, int32_t torch_id, float amount);
/* TorchID.TorchColor. */
void tr_light_torch_color(const struct tr_tick_sim *sim, int32_t torch_id, float *r, float *g, float *b);
/* Lighting.GetColor (Vector3), Lighting.Brightness, Lighting.GetSubLight. */
tr_light_vec3_t tr_light_get_color(const struct tr_tick_sim *sim, int32_t x, int32_t y);
/* Lighting.GetColor(int, int): bytes (alpha 255). */
void tr_light_get_color_rgb(const struct tr_tick_sim *sim, int32_t x, int32_t y,
                            uint8_t *r, uint8_t *g, uint8_t *b);
float tr_light_brightness(const struct tr_tick_sim *sim, int32_t x, int32_t y);
tr_light_vec3_t tr_light_get_sub_light(const struct tr_tick_sim *sim, float px, float py);
/* Main.hslToRgb (Vector3 0..1 of the Color it returns). */
void tr_light_hsl_to_rgb(float h, float s, float l, tr_light_vec3_t *out);
/* light_log: open statelog/light.zst. */
int tr_light_log_open(struct tr_tick_sim *sim, const char *statelog_dir, int32_t level);
void tr_light_log_tick(struct tr_tick_sim *sim, int32_t tick);
void tr_light_log_close(struct tr_tick_sim *sim);
/* The 'S' (after the scan) and 'B' (after Present) records. */
int tr_light_log_scan(struct tr_tick_sim *sim);
int tr_light_log_present(struct tr_tick_sim *sim);

#endif
