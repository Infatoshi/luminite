/*
 * cuda_batch_render.cu: Pure CUDA fused batched sprite renderer (zero sim headers).
 *
 * Uploads one shared read-only GPU copy of compacted gameplay sprites from LATL
 * sprites.atlas, transfers contiguous [B, ...] pinned scenes in one cudaMemcpyAsync,
 * and composites all B environments in one fused kernel into [B, H, W, 4] RGBA8
 * and optional [B, 3, H, W] NCHW uint8 GPU memory.
 */

#include "cuda_batch_render.h"

#include <cuda_runtime.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CUDA_CHECK(call)                                                       \
    do {                                                                       \
        cudaError_t _e = (call);                                               \
        if (_e != cudaSuccess) {                                               \
            fprintf(stderr, "[batch-render] CUDA error %s:%d: %s\n",           \
                    __FILE__, __LINE__, cudaGetErrorString(_e));               \
            return -1;                                                         \
        }                                                                      \
    } while (0)

/* 16-byte GPU sprite descriptor */
typedef struct {
    uint64_t off;
    uint16_t w;
    uint16_t h;
    uint8_t avg[4];
} lum_gpu_spr_t;

struct lum_br_ctx {
    int max_envs;
    int width;
    int height;
    int grid_w;
    int grid_h;
    int gpu_id;
    int want_nchw;
    int has_atlas;

    uint8_t *d_atlas_px;
    lum_gpu_spr_t *d_sprites;
    size_t atlas_bytes;
    int n_sprites;
    uint16_t *h_spr_w;
    uint16_t *h_spr_h;

    int32_t h_tile_spr[LUM_BR_TILE_CAP];
    int32_t h_wall_spr[LUM_BR_WALL_CAP];
    int32_t h_liq_spr[LUM_BR_LIQ_CAP];
    int32_t h_bg_spr[LUM_BR_BG_CAP];
    int32_t h_npc_spr[LUM_BR_NPC_CAP];
    int32_t h_item_spr[LUM_BR_ITEM_CAP];
    int32_t h_proj_spr[LUM_BR_PROJ_CAP];
    int32_t h_ply_spr[LUM_BR_PLY_CAP];
    int32_t h_hair_spr[LUM_BR_HAIR_CAP];
    int32_t h_armor_head_spr[LUM_BR_ARMOR_CAP];
    int32_t h_armor_body_spr[LUM_BR_ARMOR_CAP];
    int32_t h_armor_legs_spr[LUM_BR_ARMOR_CAP];
    int32_t h_tree_top_spr;
    int32_t h_tree_branch_spr;
    int32_t h_crown_spr;

    int32_t *d_tile_spr;
    int32_t *d_wall_spr;
    int32_t *d_liq_spr;
    int32_t *d_bg_spr;

    uint8_t *h_scene_raw;
    uint8_t *d_scene_raw;
    size_t off_tiles;
    size_t off_ents;
    size_t scene_bytes_max;

    lum_br_env_meta_t *h_meta;
    lum_br_tile_t *h_tiles;
    lum_br_ent_t *h_ents;

    uint8_t *d_rgba;
    uint8_t *d_nchw;

    cudaStream_t stream;
    cudaEvent_t ev_start;
    cudaEvent_t ev_h2d;
    cudaEvent_t ev_end;
};

static uint32_t br_rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t br_rd_u16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint64_t br_rd_u64(const uint8_t *p) {
    return (uint64_t)br_rd_u32(p) | ((uint64_t)br_rd_u32(p + 4) << 32);
}

static int br_parse_prefixed_int(const char *name, const char *prefix, int *out_id) {
    size_t plen = strlen(prefix);
    if (strncmp(name, prefix, plen) != 0) return 0;
    const char *s = name + plen;
    if (*s < '0' || *s > '9') return 0;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!end || *end != '\0' || v < 0 || v > 100000) return 0;
    *out_id = (int)v;
    return 1;
}

static int br_classify_sprite(const char *name, int *cat, int *id) {
    int v = 0;
    if (br_parse_prefixed_int(name, "Tiles_", &v) && v < LUM_BR_TILE_CAP) { *cat = 1; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Wall_", &v) && v < LUM_BR_WALL_CAP) { *cat = 2; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Liquid_", &v) && v < LUM_BR_LIQ_CAP) { *cat = 3; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Background_", &v) && v < LUM_BR_BG_CAP) { *cat = 4; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "NPC_", &v) && v < LUM_BR_NPC_CAP) { *cat = 5; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Item_", &v) && v < LUM_BR_ITEM_CAP) { *cat = 6; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Projectile_", &v) && v < LUM_BR_PROJ_CAP) { *cat = 7; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Player_0_", &v) && v < LUM_BR_PLY_CAP) { *cat = 8; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Player_Hair_", &v) && v < LUM_BR_HAIR_CAP) { *cat = 9; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Armor_Head_", &v) && v < LUM_BR_ARMOR_CAP) { *cat = 10; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Armor_Body_", &v) && v < LUM_BR_ARMOR_CAP) { *cat = 11; *id = v; return 1; }
    if (br_parse_prefixed_int(name, "Armor_Legs_", &v) && v < LUM_BR_ARMOR_CAP) { *cat = 12; *id = v; return 1; }
    if (strcmp(name, "Tree_Tops_0") == 0) { *cat = 13; *id = 0; return 1; }
    if (strcmp(name, "Tree_Branches_0") == 0) { *cat = 14; *id = 0; return 1; }
    if (strcmp(name, "Extra_39") == 0) { *cat = 15; *id = 0; return 1; }
    return 0;
}

static void br_init_tables(lum_br_ctx_t *ctx) {
    for (int i = 0; i < LUM_BR_TILE_CAP; i++) ctx->h_tile_spr[i] = -1;
    for (int i = 0; i < LUM_BR_WALL_CAP; i++) ctx->h_wall_spr[i] = -1;
    for (int i = 0; i < LUM_BR_LIQ_CAP; i++) ctx->h_liq_spr[i] = -1;
    for (int i = 0; i < LUM_BR_BG_CAP; i++) ctx->h_bg_spr[i] = -1;
    for (int i = 0; i < LUM_BR_NPC_CAP; i++) ctx->h_npc_spr[i] = -1;
    for (int i = 0; i < LUM_BR_ITEM_CAP; i++) ctx->h_item_spr[i] = -1;
    for (int i = 0; i < LUM_BR_PROJ_CAP; i++) ctx->h_proj_spr[i] = -1;
    for (int i = 0; i < LUM_BR_PLY_CAP; i++) ctx->h_ply_spr[i] = -1;
    for (int i = 0; i < LUM_BR_HAIR_CAP; i++) ctx->h_hair_spr[i] = -1;
    for (int i = 0; i < LUM_BR_ARMOR_CAP; i++) {
        ctx->h_armor_head_spr[i] = -1;
        ctx->h_armor_body_spr[i] = -1;
        ctx->h_armor_legs_spr[i] = -1;
    }
    ctx->h_tree_top_spr = -1;
    ctx->h_tree_branch_spr = -1;
    ctx->h_crown_spr = -1;
}

static int br_load_atlas_gpu(lum_br_ctx_t *ctx, const char *atlas_path) {
    FILE *f = fopen(atlas_path, "rb");
    if (!f) {
        fprintf(stderr, "[batch-render] atlas not found at %s; using procedural fallback\n", atlas_path);
        return 0;
    }
    uint8_t hdr[12];
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "LATL", 4) != 0 || br_rd_u32(hdr + 4) != 1u) {
        fprintf(stderr, "[batch-render] invalid LATL header in %s\n", atlas_path);
        fclose(f);
        return -1;
    }
    uint32_t count = br_rd_u32(hdr + 8);
    if (count == 0 || count > 200000u) {
        fclose(f);
        return -1;
    }
    size_t idx_bytes = (size_t)count * 64u;
    uint8_t *idx_raw = (uint8_t *)malloc(idx_bytes);
    if (!idx_raw) { fclose(f); return -1; }
    if (fread(idx_raw, 1, idx_bytes, f) != idx_bytes) {
        free(idx_raw); fclose(f); return -1;
    }
    uint64_t data_base = 12ull + (uint64_t)idx_bytes;

    int n_sel = 0;
    size_t total_px_bytes = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = idx_raw + (size_t)i * 64u;
        char name[49];
        memcpy(name, e, 48);
        name[48] = '\0';
        int cat = 0, id = 0;
        if (!br_classify_sprite(name, &cat, &id)) continue;
        uint16_t w = br_rd_u16(e + 48);
        uint16_t h = br_rd_u16(e + 50);
        if (w == 0 || h == 0) continue;
        size_t nb = (size_t)w * (size_t)h * 4u;
        total_px_bytes += (nb + 15u) & ~15u;
        n_sel++;
    }
    if (n_sel == 0) {
        free(idx_raw);
        fclose(f);
        return 0;
    }

    lum_gpu_spr_t *h_spr = (lum_gpu_spr_t *)calloc((size_t)n_sel, sizeof(lum_gpu_spr_t));
    uint8_t *h_px = (uint8_t *)malloc(total_px_bytes);
    ctx->h_spr_w = (uint16_t *)calloc((size_t)n_sel, sizeof(uint16_t));
    ctx->h_spr_h = (uint16_t *)calloc((size_t)n_sel, sizeof(uint16_t));
    if (!h_spr || !h_px || !ctx->h_spr_w || !ctx->h_spr_h) {
        free(h_spr); free(h_px); free(idx_raw); fclose(f);
        return -1;
    }

    int cur = 0;
    size_t cur_off = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = idx_raw + (size_t)i * 64u;
        char name[49];
        memcpy(name, e, 48);
        name[48] = '\0';
        int cat = 0, id = 0;
        if (!br_classify_sprite(name, &cat, &id)) continue;
        uint16_t w = br_rd_u16(e + 48);
        uint16_t h = br_rd_u16(e + 50);
        if (w == 0 || h == 0) continue;
        uint64_t src_off = br_rd_u64(e + 56);
        size_t nb = (size_t)w * (size_t)h * 4u;
        if (fseek(f, (long)(data_base + src_off), SEEK_SET) != 0 ||
            fread(h_px + cur_off, 1, nb, f) != nb) {
            free(h_spr); free(h_px); free(idx_raw); fclose(f);
            return -1;
        }
        h_spr[cur].off = (uint64_t)cur_off;
        h_spr[cur].w = w;
        h_spr[cur].h = h;
        memcpy(h_spr[cur].avg, e + 52, 4);
        ctx->h_spr_w[cur] = w;
        ctx->h_spr_h[cur] = h;

        switch (cat) {
        case 1: ctx->h_tile_spr[id] = cur; break;
        case 2: ctx->h_wall_spr[id] = cur; break;
        case 3: ctx->h_liq_spr[id] = cur; break;
        case 4: ctx->h_bg_spr[id] = cur; break;
        case 5: ctx->h_npc_spr[id] = cur; break;
        case 6: ctx->h_item_spr[id] = cur; break;
        case 7: ctx->h_proj_spr[id] = cur; break;
        case 8: ctx->h_ply_spr[id] = cur; break;
        case 9: ctx->h_hair_spr[id] = cur; break;
        case 10: ctx->h_armor_head_spr[id] = cur; break;
        case 11: ctx->h_armor_body_spr[id] = cur; break;
        case 12: ctx->h_armor_legs_spr[id] = cur; break;
        case 13: ctx->h_tree_top_spr = cur; break;
        case 14: ctx->h_tree_branch_spr = cur; break;
        case 15: ctx->h_crown_spr = cur; break;
        }
        cur_off += (nb + 15u) & ~15u;
        cur++;
    }
    fclose(f);
    free(idx_raw);

    CUDA_CHECK(cudaMalloc(&ctx->d_atlas_px, cur_off));
    CUDA_CHECK(cudaMalloc(&ctx->d_sprites, (size_t)cur * sizeof(lum_gpu_spr_t)));
    CUDA_CHECK(cudaMemcpy(ctx->d_atlas_px, h_px, cur_off, cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(ctx->d_sprites, h_spr, (size_t)cur * sizeof(lum_gpu_spr_t), cudaMemcpyHostToDevice));

    free(h_px);
    free(h_spr);

    ctx->atlas_bytes = cur_off;
    ctx->n_sprites = cur;
    ctx->has_atlas = 1;
    return 0;
}

/* ---- Fused batched CUDA render kernel ---------------------------------- */

__device__ __forceinline__ int d_lerp_i(int a, int b, float t) {
    return a + __float2int_rn((float)(b - a) * t);
}

__device__ __forceinline__ void d_blend(int &dr, int &dg, int &db, int sr, int sg, int sb, int sa) {
    if (sa >= 255) {
        dr = sr; dg = sg; db = sb;
    } else if (sa > 0) {
        int ia = 255 - sa;
        dr = (sr * sa + dr * ia + 127) / 255;
        dg = (sg * sa + dg * ia + 127) / 255;
        db = (sb * sa + db * ia + 127) / 255;
    }
}

__device__ __forceinline__ bool d_slope_keep(int slope, int x, int y) {
    switch (slope) {
    case 1: return y >= x;
    case 2: return y >= 15 - x;
    case 3: return y <= 15 - x;
    case 4: return y <= x;
    default: return true;
    }
}

__device__ __forceinline__ void d_fallback_tile_rgb(uint16_t t, int &r, int &g, int &b) {
    switch (t) {
    case 0: r = 151; g = 107; b = 75; break;
    case 1: r = 128; g = 128; b = 128; break;
    case 2: r = 56;  g = 168; b = 64; break;
    case 4: r = 255; g = 210; b = 80; break;
    case 5: r = 115; g = 80;  b = 50; break;
    case 6: r = 175; g = 148; b = 128; break;
    case 7: r = 196; g = 116; b = 64; break;
    case 8: r = 235; g = 200; b = 60; break;
    case 9: r = 195; g = 205; b = 215; break;
    default: r = 130; g = 120; b = 110; break;
    }
}

__device__ __forceinline__ uchar4 d_sample_spr(const uint8_t * __restrict__ atlas_px,
                                               const lum_gpu_spr_t * __restrict__ sprites,
                                               int32_t sid, int sx, int sy) {
    lum_gpu_spr_t sp = sprites[sid];
    if (sx < 0 || sy < 0 || sx >= (int)sp.w || sy >= (int)sp.h) {
        return make_uchar4(0, 0, 0, 0);
    }
    const uchar4 *base = (const uchar4 *)(atlas_px + sp.off);
    return __ldg(&base[(size_t)sy * (size_t)sp.w + (size_t)sx]);
}

__global__ void lum_batch_render_kernel(
    const lum_br_env_meta_t * __restrict__ metas,
    const lum_br_tile_t * __restrict__ tiles,
    const lum_br_ent_t * __restrict__ ents,
    const uint8_t * __restrict__ atlas_px,
    const lum_gpu_spr_t * __restrict__ sprites,
    const int32_t * __restrict__ tile_spr,
    const int32_t * __restrict__ wall_spr,
    const int32_t * __restrict__ liq_spr,
    const int32_t * __restrict__ bg_spr,
    uint8_t * __restrict__ out_rgba,
    uint8_t * __restrict__ out_nchw,
    int n_envs, int W, int H, int grid_w, int grid_h, int has_atlas)
{
    int b = blockIdx.z;
    if (b >= n_envs) return;

    __shared__ lum_br_env_meta_t s_meta;
    __shared__ lum_br_ent_t s_ents[LUM_BR_MAX_ENTS];

    int tid = threadIdx.y * blockDim.x + threadIdx.x;
    if (tid == 0) s_meta = metas[b];
    __syncthreads();

    int n_ents = s_meta.n_ents;
    if (n_ents > LUM_BR_MAX_ENTS) n_ents = LUM_BR_MAX_ENTS;
    const lum_br_ent_t *env_ents = ents + (size_t)b * LUM_BR_MAX_ENTS;
    if (tid < n_ents) s_ents[tid] = env_ents[tid];
    __syncthreads();

    int px = blockIdx.x * blockDim.x + threadIdx.x;
    int py = blockIdx.y * blockDim.y + threadIdx.y;
    if (px >= W || py >= H) return;

    float wx_f = s_meta.cam_x + (float)px;
    float wy_f = s_meta.cam_y + (float)py;
    int wx = __float2int_rd(wx_f);
    int wy = __float2int_rd(wy_f);
    int tx = wx >> 4;
    int ty = wy >> 4;
    int lx = wx & 15;
    int ly = wy & 15;

    int gx = tx - s_meta.tx0;
    int gy = ty - s_meta.ty0;
    const lum_br_tile_t *env_tiles = tiles + (size_t)b * (size_t)(grid_w * grid_h);
    lum_br_tile_t cell;
    bool in_grid = (gx >= 0 && gy >= 0 && gx < grid_w && gy < grid_h);
    if (in_grid) cell = env_tiles[gy * grid_w + gx];
    else { memset(&cell, 0, sizeof(cell)); }

    /* ---- 1. Sky / Underground / Underworld backdrop ---- */
    int r = 14, g = 10, bl = 9;
    float f = (H > 1) ? ((float)py / (float)(H - 1)) : 0.0f;
    if (s_meta.cam_y + (float)H * 0.5f > s_meta.underworld_px) {
        r = d_lerp_i(18, 145, f);
        g = d_lerp_i(6, 38, f);
        bl = d_lerp_i(10, 14, f);
    } else if (wy_f < s_meta.surface_px) {
        float dawn = 0.0f, dusk = 0.0f, night = 0.0f;
        if (s_meta.day_time) {
            if (s_meta.time_val < 7200.0f) dawn = 1.0f - s_meta.time_val / 7200.0f;
            else if (s_meta.time_val > 46800.0f) dusk = (s_meta.time_val - 46800.0f) / 7200.0f;
        } else {
            night = 1.0f;
            if (s_meta.time_val < 2700.0f) {
                dusk = (1.0f - s_meta.time_val / 2700.0f) * 0.55f;
                night = 1.0f - dusk * 0.6f;
            } else if (s_meta.time_val > 29700.0f) {
                dawn = ((s_meta.time_val - 29700.0f) / 2700.0f) * 0.55f;
                night = 1.0f - dawn * 0.6f;
            }
        }
        int top_r = d_lerp_i(74, 8, night),   top_g = d_lerp_i(102, 11, night), top_b = d_lerp_i(252, 28, night);
        int mid_r = d_lerp_i(118, 12, night), mid_g = d_lerp_i(158, 17, night), mid_b = d_lerp_i(255, 40, night);
        int bot_r = d_lerp_i(170, 18, night), bot_g = d_lerp_i(208, 25, night), bot_b = d_lerp_i(255, 56, night);
        if (dawn > 0.0f) {
            top_r = d_lerp_i(top_r, 64, dawn * 0.7f); top_g = d_lerp_i(top_g, 82, dawn * 0.7f); top_b = d_lerp_i(top_b, 178, dawn * 0.7f);
            mid_r = d_lerp_i(mid_r, 198, dawn * 0.75f); mid_g = d_lerp_i(mid_g, 146, dawn * 0.75f); mid_b = d_lerp_i(mid_b, 182, dawn * 0.75f);
            bot_r = d_lerp_i(bot_r, 250, dawn * 0.85f); bot_g = d_lerp_i(bot_g, 186, dawn * 0.85f); bot_b = d_lerp_i(bot_b, 128, dawn * 0.85f);
        }
        if (dusk > 0.0f) {
            top_r = d_lerp_i(top_r, 44, dusk * 0.8f); top_g = d_lerp_i(top_g, 48, dusk * 0.8f); top_b = d_lerp_i(top_b, 128, dusk * 0.8f);
            mid_r = d_lerp_i(mid_r, 172, dusk * 0.8f); mid_g = d_lerp_i(mid_g, 96, dusk * 0.8f); mid_b = d_lerp_i(mid_b, 146, dusk * 0.8f);
            bot_r = d_lerp_i(bot_r, 244, dusk * 0.9f); bot_g = d_lerp_i(bot_g, 134, dusk * 0.9f); bot_b = d_lerp_i(bot_b, 92, dusk * 0.9f);
        }
        if (f < 0.5f) {
            float u = f * 2.0f;
            r = d_lerp_i(top_r, mid_r, u); g = d_lerp_i(top_g, mid_g, u); bl = d_lerp_i(top_b, mid_b, u);
        } else {
            float u = (f - 0.5f) * 2.0f;
            r = d_lerp_i(mid_r, bot_r, u); g = d_lerp_i(mid_g, bot_g, u); bl = d_lerp_i(mid_b, bot_b, u);
        }
        if (has_atlas && night < 0.4f) {
            int32_t bg0 = bg_spr[0];
            if (bg0 >= 0) {
                lum_gpu_spr_t sp = sprites[bg0];
                int sy0 = __float2int_rd(f * (float)(sp.h - 1));
                uchar4 spx = d_sample_spr(atlas_px, sprites, bg0, sp.w >> 1, sy0);
                float bw = 0.85f * (1.0f - night) * (1.0f - dawn * 0.7f) * (1.0f - dusk * 0.7f);
                r = d_lerp_i(r, spx.x, bw);
                g = d_lerp_i(g, spx.y, bw);
                bl = d_lerp_i(bl, spx.z, bw);
            }
        }
    } else if (wy_f < s_meta.underworld_px && (cell.wlr || cell.wlg || cell.wlb)) {
        int32_t bgsid = has_atlas ? bg_spr[(wy_f < s_meta.rock_px) ? 1 : 3] : -1;
        if (bgsid >= 0) {
            lum_gpu_spr_t sp = sprites[bgsid];
            int sx = ((wx % (int)sp.w) + (int)sp.w) % (int)sp.w;
            int sy = ((wy % (int)sp.h) + (int)sp.h) % (int)sp.h;
            uchar4 spx = d_sample_spr(atlas_px, sprites, bgsid, sx, sy);
            r = (int)spx.x * (int)cell.wlr / 255;
            g = (int)spx.y * (int)cell.wlg / 255;
            bl = (int)spx.z * (int)cell.wlb / 255;
        } else {
            int br = (wy_f < s_meta.rock_px) ? 74 : 52;
            int bgc = (wy_f < s_meta.rock_px) ? 54 : 52;
            int bb = (wy_f < s_meta.rock_px) ? 40 : 58;
            r = br * (int)cell.wlr / 255;
            g = bgc * (int)cell.wlg / 255;
            bl = bb * (int)cell.wlb / 255;
        }
    }

    /* ---- 2. Background walls (center + 8px neighbor overhang) ---- */
    if (in_grid) {
        bool wall_drawn = false;
        if (cell.flags & LUM_BR_TF_HAS_WALL) {
            int32_t wsid = (has_atlas && cell.wall_type < LUM_BR_WALL_CAP) ? wall_spr[cell.wall_type] : -1;
            if (wsid >= 0) {
                uchar4 wp = d_sample_spr(atlas_px, sprites, wsid, cell.wall_fx + 8 + lx, cell.wall_fy + 8 + ly);
                if (wp.w) {
                    d_blend(r, g, bl,
                            (int)wp.x * (int)cell.wlr / 255,
                            (int)wp.y * (int)cell.wlg / 255,
                            (int)wp.z * (int)cell.wlb / 255, wp.w);
                    if (wp.w == 255) wall_drawn = true;
                }
            } else {
                r = 60 * (int)cell.wlr / 255;
                g = 46 * (int)cell.wlg / 255;
                bl = 36 * (int)cell.wlb / 255;
                wall_drawn = true;
            }
        }
        if (!wall_drawn && has_atlas) {
            int nx = gx + (lx < 8 ? -1 : 1);
            int ny = gy + (ly < 8 ? -1 : 1);
            int dx_off[2] = { nx, gx };
            int dy_off[2] = { gy, ny };
            for (int k = 0; k < 2; k++) {
                int cx = dx_off[k], cy = dy_off[k];
                if (cx < 0 || cy < 0 || cx >= grid_w || cy >= grid_h) continue;
                lum_br_tile_t nc = env_tiles[cy * grid_w + cx];
                if (!(nc.flags & LUM_BR_TF_HAS_WALL) || nc.wall_type >= LUM_BR_WALL_CAP) continue;
                int32_t wsid = wall_spr[nc.wall_type];
                if (wsid < 0) continue;
                int nlx = lx + (gx - cx) * 16 + 8;
                int nly = ly + (gy - cy) * 16 + 8;
                if (nlx >= 0 && nlx < 32 && nly >= 0 && nly < 32) {
                    uchar4 wp = d_sample_spr(atlas_px, sprites, wsid, nc.wall_fx + nlx, nc.wall_fy + nly);
                    if (wp.w) {
                        d_blend(r, g, bl,
                                (int)wp.x * (int)nc.wlr / 255,
                                (int)wp.y * (int)nc.wlg / 255,
                                (int)wp.z * (int)nc.wlb / 255, wp.w);
                        break;
                    }
                }
            }
        }
    }

    /* ---- 3. Foreground tile ---- */
    int solid_slope = 0;
    bool opaque_solid = false;
    if (in_grid && (cell.flags & LUM_BR_TF_ACTIVE)) {
        int half = (cell.flags & LUM_BR_TF_HALF) ? 1 : 0;
        int slope = (int)((cell.flags & LUM_BR_TF_SLOPE_MSK) >> LUM_BR_TF_SLOPE_SH);
        if (cell.flags & LUM_BR_TF_SOLID) {
            solid_slope = slope;
            if (!half && !slope) opaque_solid = true;
        }
        bool keep = true;
        int sy_off = ly;
        if (half) {
            if (ly < 8) keep = false;
            else sy_off = ly - 8;
        }
        if (keep && slope && !d_slope_keep(slope, lx, ly)) keep = false;
        if (keep) {
            int32_t tsid = (has_atlas && cell.tile_type < LUM_BR_TILE_CAP) ? tile_spr[cell.tile_type] : -1;
            if (tsid >= 0) {
                uchar4 tp = d_sample_spr(atlas_px, sprites, tsid, cell.fx + lx, cell.fy + sy_off);
                if (tp.w) {
                    d_blend(r, g, bl,
                            (int)tp.x * (int)cell.lr / 255,
                            (int)tp.y * (int)cell.lg / 255,
                            (int)tp.z * (int)cell.lb / 255, tp.w);
                }
            } else {
                int fr, fg, fb;
                d_fallback_tile_rgb(cell.tile_type, fr, fg, fb);
                r = fr * (int)cell.lr / 255;
                g = fg * (int)cell.lg / 255;
                bl = fb * (int)cell.lb / 255;
            }
        }
    }

    /* ---- 4. Tree canopies & entities (shared-memory cached) ---- */
    for (int i = 0; i < n_ents; i++) {
        lum_br_ent_t e = s_ents[i];
        if (px < (int)e.dx || py < (int)e.dy ||
            px >= (int)e.dx + (int)e.dw || py >= (int)e.dy + (int)e.dh) {
            continue;
        }
        if (e.spr_id < 0) {
            d_blend(r, g, bl, e.r, e.g, e.b, e.a);
        } else {
            int ox = px - (int)e.dx;
            int oy = py - (int)e.dy;
            int usx = (e.dw == e.sw) ? ox : (ox * (int)e.sw / (int)e.dw);
            int usy = (e.dh == e.sh) ? oy : (oy * (int)e.sh / (int)e.dh);
            if (e.flip & 1u) usx = (int)e.sw - 1 - usx;
            uchar4 ep = d_sample_spr(atlas_px, sprites, e.spr_id, (int)e.sx + usx, (int)e.sy + usy);
            if (ep.w) {
                d_blend(r, g, bl,
                        (int)ep.x * (int)e.r / 255,
                        (int)ep.y * (int)e.g / 255,
                        (int)ep.z * (int)e.b / 255,
                        (int)ep.w * (int)e.a / 255);
            }
        }
    }

    /* ---- 5. Liquid overlay ---- */
    if (in_grid && cell.liq_amt > 0 && !opaque_solid) {
        bool is_surf = (cell.flags & LUM_BR_TF_LIQ_SURF) != 0;
        int hpx = is_surf ? ((cell.liq_amt * 16 + 254) / 255) : 16;
        if (hpx < 1) hpx = 1;
        if (hpx > 16) hpx = 16;
        int top_off = 16 - hpx;
        if (ly >= top_off && !(solid_slope && d_slope_keep(solid_slope, lx, ly))) {
            int lt = (int)cell.liq_type;
            int lr = (int)cell.wlr, lg = (int)cell.wlg, lb = (int)cell.wlb;
            int la = (cell.flags & LUM_BR_TF_HAS_WALL) ? 135 : 205;
            int l_idx = (lt == 1) ? 1 : (lt == 2 ? 11 : (lt == 3 ? 14 : 0));
            if (lt == 1) { lr = 255; lg = 255; lb = 255; la = 240; }
            else if (lt == 2) { la = 235; }
            else if (lt == 3) { lr = 210; lg = 165; lb = 255; la = 185; }
            int32_t lsid = has_atlas ? liq_spr[l_idx] : -1;
            if (lsid < 0 && has_atlas) lsid = liq_spr[0];
            if (lsid >= 0) {
                lum_gpu_spr_t lsp = sprites[lsid];
                int ly_liq = ly - top_off;
                int sy = is_surf ? (ly_liq < (int)lsp.h ? ly_liq : (int)lsp.h - 1)
                                 : ((lsp.h >= 16) ? (4 + (ly_liq % 12)) : (ly_liq % (int)lsp.h));
                int sx = (lx < (int)lsp.w) ? lx : (lx % (int)lsp.w);
                uchar4 lp = d_sample_spr(atlas_px, sprites, lsid, sx, sy);
                if (lp.w) {
                    d_blend(r, g, bl,
                            (int)lp.x * lr / 255, (int)lp.y * lg / 255, (int)lp.z * lb / 255,
                            (int)lp.w * la / 255);
                }
            } else if (lt == 1) {
                d_blend(r, g, bl, 240, 90, 20, la);
            } else {
                d_blend(r, g, bl, 40 * lr / 255, 110 * lg / 255, 220 * lb / 255, la);
            }
        }
    }

    /* ---- 6. Coalesced output writes ([B, H, W, 4] RGBA8 and optional [B, 3, H, W] NCHW) ---- */
    size_t pix_idx = ((size_t)b * (size_t)H + (size_t)py) * (size_t)W + (size_t)px;
    if (out_rgba) {
        ((uchar4 *)out_rgba)[pix_idx] = make_uchar4((uint8_t)r, (uint8_t)g, (uint8_t)bl, 255);
    }
    if (out_nchw) {
        size_t hw = (size_t)H * (size_t)W;
        size_t plane_off = (size_t)py * (size_t)W + (size_t)px;
        size_t base = (size_t)b * 3u * hw;
        out_nchw[base + 0u * hw + plane_off] = (uint8_t)r;
        out_nchw[base + 1u * hw + plane_off] = (uint8_t)g;
        out_nchw[base + 2u * hw + plane_off] = (uint8_t)bl;
    }
}

extern "C" lum_br_ctx_t *lum_br_create(int max_envs, int width, int height,
                                       const char *atlas_path, int gpu_id, int want_nchw) {
    if (max_envs <= 0 || width <= 0 || height <= 0) return NULL;
    if (gpu_id >= 0 && cudaSetDevice(gpu_id) != cudaSuccess) {
        fprintf(stderr, "[batch-render] failed to select GPU %d\n", gpu_id);
        return NULL;
    }

    lum_br_ctx_t *ctx = (lum_br_ctx_t *)calloc(1, sizeof(lum_br_ctx_t));
    if (!ctx) return NULL;
    ctx->max_envs = max_envs;
    ctx->width = width;
    ctx->height = height;
    ctx->grid_w = width / 16 + 4;
    ctx->grid_h = height / 16 + 4;
    ctx->gpu_id = gpu_id;
    ctx->want_nchw = want_nchw ? 1 : 0;
    br_init_tables(ctx);

    if (atlas_path && atlas_path[0] && strcmp(atlas_path, "none") != 0) {
        if (br_load_atlas_gpu(ctx, atlas_path) != 0) {
            lum_br_destroy(ctx);
            return NULL;
        }
    }

    if (cudaMalloc(&ctx->d_tile_spr, sizeof(ctx->h_tile_spr)) != cudaSuccess ||
        cudaMalloc(&ctx->d_wall_spr, sizeof(ctx->h_wall_spr)) != cudaSuccess ||
        cudaMalloc(&ctx->d_liq_spr, sizeof(ctx->h_liq_spr)) != cudaSuccess ||
        cudaMalloc(&ctx->d_bg_spr, sizeof(ctx->h_bg_spr)) != cudaSuccess) {
        lum_br_destroy(ctx);
        return NULL;
    }
    cudaMemcpy(ctx->d_tile_spr, ctx->h_tile_spr, sizeof(ctx->h_tile_spr), cudaMemcpyHostToDevice);
    cudaMemcpy(ctx->d_wall_spr, ctx->h_wall_spr, sizeof(ctx->h_wall_spr), cudaMemcpyHostToDevice);
    cudaMemcpy(ctx->d_liq_spr, ctx->h_liq_spr, sizeof(ctx->h_liq_spr), cudaMemcpyHostToDevice);
    cudaMemcpy(ctx->d_bg_spr, ctx->h_bg_spr, sizeof(ctx->h_bg_spr), cudaMemcpyHostToDevice);

    size_t meta_bytes = (size_t)max_envs * sizeof(lum_br_env_meta_t);
    size_t tiles_bytes = (size_t)max_envs * (size_t)(ctx->grid_w * ctx->grid_h) * sizeof(lum_br_tile_t);
    size_t ents_bytes = (size_t)max_envs * (size_t)LUM_BR_MAX_ENTS * sizeof(lum_br_ent_t);
    ctx->off_tiles = (meta_bytes + 63u) & ~63u;
    ctx->off_ents = (ctx->off_tiles + tiles_bytes + 63u) & ~63u;
    ctx->scene_bytes_max = ctx->off_ents + ents_bytes;

    if (cudaHostAlloc(&ctx->h_scene_raw, ctx->scene_bytes_max, cudaHostAllocDefault) != cudaSuccess ||
        cudaMalloc(&ctx->d_scene_raw, ctx->scene_bytes_max) != cudaSuccess) {
        lum_br_destroy(ctx);
        return NULL;
    }
    ctx->h_meta = (lum_br_env_meta_t *)(ctx->h_scene_raw);
    ctx->h_tiles = (lum_br_tile_t *)(ctx->h_scene_raw + ctx->off_tiles);
    ctx->h_ents = (lum_br_ent_t *)(ctx->h_scene_raw + ctx->off_ents);

    size_t rgba_bytes = (size_t)max_envs * (size_t)width * (size_t)height * 4u;
    if (cudaMalloc(&ctx->d_rgba, rgba_bytes) != cudaSuccess) {
        lum_br_destroy(ctx);
        return NULL;
    }
    if (ctx->want_nchw) {
        size_t nchw_bytes = (size_t)max_envs * 3u * (size_t)width * (size_t)height;
        if (cudaMalloc(&ctx->d_nchw, nchw_bytes) != cudaSuccess) {
            lum_br_destroy(ctx);
            return NULL;
        }
    }

    if (cudaStreamCreate(&ctx->stream) != cudaSuccess ||
        cudaEventCreate(&ctx->ev_start) != cudaSuccess ||
        cudaEventCreate(&ctx->ev_h2d) != cudaSuccess ||
        cudaEventCreate(&ctx->ev_end) != cudaSuccess) {
        lum_br_destroy(ctx);
        return NULL;
    }
    return ctx;
}

extern "C" void lum_br_destroy(lum_br_ctx_t *ctx) {
    if (!ctx) return;
    if (ctx->ev_end) cudaEventDestroy(ctx->ev_end);
    if (ctx->ev_h2d) cudaEventDestroy(ctx->ev_h2d);
    if (ctx->ev_start) cudaEventDestroy(ctx->ev_start);
    if (ctx->stream) cudaStreamDestroy(ctx->stream);
    if (ctx->d_nchw) cudaFree(ctx->d_nchw);
    if (ctx->d_rgba) cudaFree(ctx->d_rgba);
    if (ctx->d_scene_raw) cudaFree(ctx->d_scene_raw);
    if (ctx->h_scene_raw) cudaFreeHost(ctx->h_scene_raw);
    if (ctx->d_bg_spr) cudaFree(ctx->d_bg_spr);
    if (ctx->d_liq_spr) cudaFree(ctx->d_liq_spr);
    if (ctx->d_wall_spr) cudaFree(ctx->d_wall_spr);
    if (ctx->d_tile_spr) cudaFree(ctx->d_tile_spr);
    if (ctx->d_sprites) cudaFree(ctx->d_sprites);
    if (ctx->d_atlas_px) cudaFree(ctx->d_atlas_px);
    free(ctx->h_spr_w);
    free(ctx->h_spr_h);
    free(ctx);
}

extern "C" void lum_br_get_host_view(const lum_br_ctx_t *ctx, lum_br_host_view_t *out) {
    if (!ctx || !out) return;
    out->max_envs = ctx->max_envs;
    out->width = ctx->width;
    out->height = ctx->height;
    out->grid_w = ctx->grid_w;
    out->grid_h = ctx->grid_h;
    out->has_atlas = ctx->has_atlas;
    out->h_meta = ctx->h_meta;
    out->h_tiles = ctx->h_tiles;
    out->h_ents = ctx->h_ents;
    out->spr_w = ctx->h_spr_w;
    out->spr_h = ctx->h_spr_h;
    out->npc_spr = ctx->h_npc_spr;
    out->item_spr = ctx->h_item_spr;
    out->proj_spr = ctx->h_proj_spr;
    out->ply_spr = ctx->h_ply_spr;
    out->hair_spr = ctx->h_hair_spr;
    out->armor_head_spr = ctx->h_armor_head_spr;
    out->armor_body_spr = ctx->h_armor_body_spr;
    out->armor_legs_spr = ctx->h_armor_legs_spr;
    out->tree_top_spr = ctx->h_tree_top_spr;
    out->tree_branch_spr = ctx->h_tree_branch_spr;
    out->crown_spr = ctx->h_crown_spr;
}

extern "C" int lum_br_render(lum_br_ctx_t *ctx, int n_envs, float *h2d_ms_out, float *kernel_ms_out) {
    if (!ctx || n_envs <= 0 || n_envs > ctx->max_envs) return -1;

    int want_timing = (h2d_ms_out != NULL || kernel_ms_out != NULL);
    if (want_timing) CUDA_CHECK(cudaEventRecord(ctx->ev_start, ctx->stream));

    if (n_envs == ctx->max_envs) {
        CUDA_CHECK(cudaMemcpyAsync(ctx->d_scene_raw, ctx->h_scene_raw,
                                   ctx->scene_bytes_max, cudaMemcpyHostToDevice, ctx->stream));
    } else {
        CUDA_CHECK(cudaMemcpyAsync(ctx->d_scene_raw, ctx->h_scene_raw,
                                   (size_t)n_envs * sizeof(lum_br_env_meta_t),
                                   cudaMemcpyHostToDevice, ctx->stream));
        CUDA_CHECK(cudaMemcpyAsync(ctx->d_scene_raw + ctx->off_tiles, ctx->h_tiles,
                                   (size_t)n_envs * (size_t)(ctx->grid_w * ctx->grid_h) * sizeof(lum_br_tile_t),
                                   cudaMemcpyHostToDevice, ctx->stream));
        CUDA_CHECK(cudaMemcpyAsync(ctx->d_scene_raw + ctx->off_ents, ctx->h_ents,
                                   (size_t)n_envs * (size_t)LUM_BR_MAX_ENTS * sizeof(lum_br_ent_t),
                                   cudaMemcpyHostToDevice, ctx->stream));
    }

    if (want_timing) CUDA_CHECK(cudaEventRecord(ctx->ev_h2d, ctx->stream));

    dim3 block(16, 16, 1);
    dim3 grid((unsigned)((ctx->width + 15) / 16),
              (unsigned)((ctx->height + 15) / 16),
              (unsigned)n_envs);

    lum_batch_render_kernel<<<grid, block, 0, ctx->stream>>>(
        (const lum_br_env_meta_t *)(ctx->d_scene_raw),
        (const lum_br_tile_t *)(ctx->d_scene_raw + ctx->off_tiles),
        (const lum_br_ent_t *)(ctx->d_scene_raw + ctx->off_ents),
        ctx->d_atlas_px, ctx->d_sprites,
        ctx->d_tile_spr, ctx->d_wall_spr, ctx->d_liq_spr, ctx->d_bg_spr,
        ctx->d_rgba, ctx->d_nchw,
        n_envs, ctx->width, ctx->height, ctx->grid_w, ctx->grid_h, ctx->has_atlas);
    CUDA_CHECK(cudaGetLastError());

    if (want_timing) {
        CUDA_CHECK(cudaEventRecord(ctx->ev_end, ctx->stream));
        CUDA_CHECK(cudaEventSynchronize(ctx->ev_end));
        float h2d_ms = 0.0f, kern_ms = 0.0f;
        CUDA_CHECK(cudaEventElapsedTime(&h2d_ms, ctx->ev_start, ctx->ev_h2d));
        CUDA_CHECK(cudaEventElapsedTime(&kern_ms, ctx->ev_h2d, ctx->ev_end));
        if (h2d_ms_out) *h2d_ms_out = h2d_ms;
        if (kernel_ms_out) *kernel_ms_out = kern_ms;
    } else {
        CUDA_CHECK(cudaStreamSynchronize(ctx->stream));
    }
    return 0;
}

extern "C" const uint8_t *lum_br_device_rgba(const lum_br_ctx_t *ctx) {
    return ctx ? ctx->d_rgba : NULL;
}

extern "C" const uint8_t *lum_br_device_nchw(const lum_br_ctx_t *ctx) {
    return ctx ? ctx->d_nchw : NULL;
}

extern "C" int lum_br_download_rgba(const lum_br_ctx_t *ctx, int n_envs, uint8_t *host_rgba) {
    if (!ctx || !host_rgba || n_envs <= 0 || n_envs > ctx->max_envs) return -1;
    size_t bytes = (size_t)n_envs * (size_t)ctx->width * (size_t)ctx->height * 4u;
    CUDA_CHECK(cudaMemcpy(host_rgba, ctx->d_rgba, bytes, cudaMemcpyDeviceToHost));
    return 0;
}

extern "C" void lum_br_stats(const lum_br_ctx_t *ctx, size_t *atlas_bytes, int *atlas_sprites,
                             int *grid_w, int *grid_h, int *has_atlas) {
    if (!ctx) return;
    if (atlas_bytes) *atlas_bytes = ctx->atlas_bytes;
    if (atlas_sprites) *atlas_sprites = ctx->n_sprites;
    if (grid_w) *grid_w = ctx->grid_w;
    if (grid_h) *grid_h = ctx->grid_h;
    if (has_atlas) *has_atlas = ctx->has_atlas;
}
