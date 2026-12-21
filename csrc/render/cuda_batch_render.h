/*
 * cuda_batch_render.h: Fused batched CUDA sprite renderer for Luminite.
 *
 * Designed for massively parallel RL / world-model / video workloads:
 *   - Uploads one shared read-only GPU copy of local sprites.atlas (LATL),
 *     compacted to gameplay sprites with O(1) device index tables.
 *   - Packs B live tr_tick_sim_t environments (pure C11 in batch_render_pack.c)
 *     into one contiguous pinned host buffer [B, ...] (meta + tiles + ents).
 *   - Transfers the entire batch in one cudaMemcpyAsync H2D and renders all B
 *     environments in one fused CUDA kernel straight into contiguous
 *     [B, H, W, 4] RGBA8 and optional [B, 3, H, W] NCHW uint8 GPU memory.
 *   - Falls back cleanly to procedural colors when atlas_path is NULL or empty.
 */
#ifndef LUMINITE_CUDA_BATCH_RENDER_H
#define LUMINITE_CUDA_BATCH_RENDER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct tr_tick_sim;

enum {
    LUM_BR_TILE_CAP  = 704,
    LUM_BR_WALL_CAP  = 352,
    LUM_BR_LIQ_CAP   = 16,
    LUM_BR_BG_CAP    = 16,
    LUM_BR_NPC_CAP   = 704,
    LUM_BR_ITEM_CAP  = 5600,
    LUM_BR_PROJ_CAP  = 1056,
    LUM_BR_PLY_CAP   = 16,
    LUM_BR_HAIR_CAP  = 176,
    LUM_BR_ARMOR_CAP = 320,
    LUM_BR_MAX_ENTS  = 96
};

/* Tile flags inside lum_br_tile_t.flags */
enum {
    LUM_BR_TF_ACTIVE    = 1u << 0,
    LUM_BR_TF_HALF      = 1u << 1,
    LUM_BR_TF_SOLID     = 1u << 2,
    LUM_BR_TF_LIQ_SURF  = 1u << 3,
    LUM_BR_TF_HAS_WALL  = 1u << 4,
    LUM_BR_TF_SLOPE_SH  = 5u,       /* bits 5..7: slope 0..4 */
    LUM_BR_TF_SLOPE_MSK = 7u << 5
};

/* 64-byte per-env metadata (contiguous [B]). */
typedef struct {
    float cam_x;
    float cam_y;
    float surface_px;
    float rock_px;
    float underworld_px;
    float time_val;
    int32_t tx0;
    int32_t ty0;
    int32_t day_time;
    int32_t bg_style;
    int32_t n_ents;
    int32_t pad[5];
} lum_br_env_meta_t;

/* 24-byte per-tile cell (contiguous [B, grid_h, grid_w]). */
typedef struct {
    uint16_t tile_type;
    uint16_t wall_type;
    int16_t fx;
    int16_t fy;
    int16_t wall_fx;
    int16_t wall_fy;
    uint8_t flags;
    uint8_t liq_amt;
    uint8_t liq_type;
    uint8_t pad0;
    uint8_t lr, lg, lb;
    uint8_t wlr, wlg, wlb;
    uint8_t pad1[2];
} lum_br_tile_t;

/* 32-byte sprite quad in screen pixels (contiguous [B, LUM_BR_MAX_ENTS]). */
typedef struct {
    int32_t spr_id;    /* >= 0: index into d_sprites[]; -1: solid fallback rect */
    int16_t dx, dy;    /* screen-space top-left pixel */
    int16_t dw, dh;    /* screen-space width, height */
    int16_t sx, sy;    /* source rect top-left in sprite */
    int16_t sw, sh;    /* source rect width, height in sprite */
    uint8_t flip;      /* bit 0: horizontal flip */
    uint8_t r, g, b, a;/* RGB tint + alpha */
    uint8_t layer;     /* 0: world/tree canopy, 1: entity */
    uint8_t pad[6];
} lum_br_ent_t;

/* Host-side view of pinned scene buffers & sprite lookup tables (for C11 packer). */
typedef struct {
    int max_envs;
    int width;
    int height;
    int grid_w;
    int grid_h;
    int has_atlas;

    lum_br_env_meta_t *h_meta;
    lum_br_tile_t *h_tiles;
    lum_br_ent_t *h_ents;

    const uint16_t *spr_w;
    const uint16_t *spr_h;
    const int32_t *npc_spr;
    const int32_t *item_spr;
    const int32_t *proj_spr;
    const int32_t *ply_spr;
    const int32_t *hair_spr;
    const int32_t *armor_head_spr;
    const int32_t *armor_body_spr;
    const int32_t *armor_legs_spr;
    int32_t tree_top_spr;
    int32_t tree_branch_spr;
    int32_t crown_spr;
} lum_br_host_view_t;

typedef struct lum_br_ctx lum_br_ctx_t;

lum_br_ctx_t *lum_br_create(int max_envs, int width, int height,
                            const char *atlas_path, int gpu_id, int want_nchw);

void lum_br_destroy(lum_br_ctx_t *ctx);

void lum_br_get_host_view(const lum_br_ctx_t *ctx, lum_br_host_view_t *out);

/* Thread-safe per-env packer (pure C11, implemented in batch_render_pack.c). */
void lum_br_pack_env(lum_br_ctx_t *ctx, int env_idx, const struct tr_tick_sim *sim);

/* Single H2D transfer + single fused batched CUDA kernel over n_envs environments. */
int lum_br_render(lum_br_ctx_t *ctx, int n_envs, float *h2d_ms_out, float *kernel_ms_out);

const uint8_t *lum_br_device_rgba(const lum_br_ctx_t *ctx); /* [B, H, W, 4] uint8 */
const uint8_t *lum_br_device_nchw(const lum_br_ctx_t *ctx); /* [B, 3, H, W] uint8 or NULL */

int lum_br_download_rgba(const lum_br_ctx_t *ctx, int n_envs, uint8_t *host_rgba);

void lum_br_stats(const lum_br_ctx_t *ctx, size_t *atlas_bytes, int *atlas_sprites,
                  int *grid_w, int *grid_h, int *has_atlas);

#ifdef __cplusplus
}
#endif

#endif /* LUMINITE_CUDA_BATCH_RENDER_H */
