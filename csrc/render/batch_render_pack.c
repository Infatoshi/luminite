/*
 * batch_render_pack.c: Pure C11 parallel scene packer for cuda_batch_render.
 *
 * Extracts visible tiles, walls, liquids, Terraria lighting, and sprite quads
 * (tree canopies/branches, dropped items, NPCs, layered player + held tool,
 * projectiles) from tr_tick_sim_t into the contiguous pinned host buffers
 * owned by lum_br_ctx_t. Thread-safe across distinct env_idx values.
 */
#include "cuda_batch_render.h"

#include <math.h>
#include <string.h>

#include "terraria/mt_env.h"
#include "terraria/tick_sim.h"
#include "terraria/world.h"

static inline int br_clamp_i(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int br_lit_floor(int v, int fl) {
    return v < fl ? fl : v;
}

static int br_tile_is_solid_at(const tr_world_t *w, const tr_tick_sim_t *sim, int32_t tx, int32_t ty) {
    if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height) return 1;
    size_t id = tr_tile_id(w, tx, ty);
    uint32_t bits = w->state[id].bits;
    if (!(bits & TR_STATE_ACTIVE) || (bits & TR_STATE_ACTUATED)) return 0;
    uint16_t t = w->tile_type[id];
    return (t < 699 && sim->world.tile_solid[t]) ? 1 : 0;
}

static void br_autotile_frame(const tr_world_t *w, const tr_tick_sim_t *sim,
                              int32_t tx, int32_t ty, int *out_fx, int *out_fy) {
    int u = br_tile_is_solid_at(w, sim, tx, ty - 1);
    int d = br_tile_is_solid_at(w, sim, tx, ty + 1);
    int l = br_tile_is_solid_at(w, sim, tx - 1, ty);
    int r = br_tile_is_solid_at(w, sim, tx + 1, ty);
    int v = (int)(((uint32_t)tx * 7u + (uint32_t)ty * 13u) % 3u);
    int fx = 18 + v * 18, fy = 18;
    if (u && d && l && r) { fx = 18 + v * 18; fy = 18; }
    else if (!u && d && l && r) { fx = 18 + v * 18; fy = 0; }
    else if (u && !d && l && r) { fx = 18 + v * 18; fy = 36; }
    else if (u && d && !l && r) { fx = 0; fy = v * 18; }
    else if (u && d && l && !r) { fx = 72; fy = v * 18; }
    else if (!u && d && !l && r) { fx = v * 36; fy = 54; }
    else if (!u && d && l && !r) { fx = 18 + v * 36; fy = 54; }
    else if (u && !d && !l && r) { fx = v * 36; fy = 72; }
    else if (u && !d && l && !r) { fx = 18 + v * 36; fy = 72; }
    else if (!u && !d && l && r) { fx = 108 + v * 18; fy = 72; }
    else if (u && d && !l && !r) { fx = 90; fy = v * 18; }
    else if (!u && d && !l && !r) { fx = 108 + v * 18; fy = 0; }
    else if (u && !d && !l && !r) { fx = 108 + v * 18; fy = 54; }
    else if (!u && !d && !l && r) { fx = 162; fy = v * 18; }
    else if (!u && !d && l && !r) { fx = 216; fy = v * 18; }
    else { fx = 162 + v * 18; fy = 54; }
    *out_fx = fx;
    *out_fy = fy;
}

static inline void br_tile_light(const tr_tick_sim_t *sim, int32_t tx, int32_t ty,
                                 int32_t px_tile, int32_t py_tile,
                                 uint8_t *r, uint8_t *g, uint8_t *b) {
    if (sim->client.on) {
        tr_mt_light_rgb(sim, tx, ty, r, g, b);
        return;
    }
    int32_t surf = (int32_t)sim->world.world_surface;
    if (ty < surf + 4) {
        if (sim->world.day_time) {
            *r = 240; *g = 242; *b = 248;
        } else {
            *r = 85; *g = 95; *b = 128;
        }
    } else {
        int dx = tx - px_tile;
        int dy = ty - py_tile;
        int d2 = dx * dx + dy * dy;
        int lum = 225 - d2 * 2;
        if (lum < 72) lum = 72;
        *r = (uint8_t)lum;
        *g = (uint8_t)(lum * 96 / 100);
        *b = (uint8_t)(lum * 88 / 100);
    }
}

static inline void br_push_ent(lum_br_ent_t *ents, int *n_ents, int view_w, int view_h,
                               int32_t spr_id, int dx, int dy, int dw, int dh,
                               int sx, int sy, int sw, int sh,
                               uint8_t flip, int r, int g, int b, int a, uint8_t layer) {
    if (*n_ents >= LUM_BR_MAX_ENTS || dw <= 0 || dh <= 0 || a <= 0) return;
    if (dx + dw <= 0 || dy + dh <= 0 || dx >= view_w || dy >= view_h) return;
    lum_br_ent_t *e = &ents[(*n_ents)++];
    e->spr_id = spr_id;
    e->dx = (int16_t)dx;
    e->dy = (int16_t)dy;
    e->dw = (int16_t)dw;
    e->dh = (int16_t)dh;
    e->sx = (int16_t)sx;
    e->sy = (int16_t)sy;
    e->sw = (int16_t)sw;
    e->sh = (int16_t)sh;
    e->flip = flip;
    e->r = (uint8_t)br_clamp_i(r, 0, 255);
    e->g = (uint8_t)br_clamp_i(g, 0, 255);
    e->b = (uint8_t)br_clamp_i(b, 0, 255);
    e->a = (uint8_t)br_clamp_i(a, 0, 255);
    e->layer = layer;
    memset(e->pad, 0, sizeof(e->pad));
}

static void br_push_player_cell(const lum_br_host_view_t *hv, lum_br_ent_t *ents, int *n_ents,
                                int32_t spr_id, int col, int row, float dx, float dy,
                                uint8_t flip, tr_tick_color_t c, int lr, int lg, int lb, int a) {
    if (spr_id < 0) return;
    int sh = (int)hv->spr_h[spr_id];
    if ((row + 1) * 56 > sh + 2) row = 0;
    br_push_ent(ents, n_ents, hv->width, hv->height, spr_id,
                (int)floorf(dx), (int)floorf(dy), 40, 56,
                col * 40, row * 56, 40, 56, flip,
                (int)c.r * lr / 255, (int)c.g * lg / 255, (int)c.b * lb / 255, a, 1);
}

void lum_br_pack_env(lum_br_ctx_t *ctx, int env_idx, const struct tr_tick_sim *sim) {
    lum_br_host_view_t hv;
    if (!ctx || !sim || !sim->ck) return;
    lum_br_get_host_view(ctx, &hv);
    if (env_idx < 0 || env_idx >= hv.max_envs) return;

    const tr_world_t *w = &sim->ck->world;
    const tr_tick_player_t *pl = &sim->players[0];
    int W = hv.width;
    int H = hv.height;
    int gw = hv.grid_w;
    int gh = hv.grid_h;

    float pcx = pl->position.x + (float)pl->width * 0.5f;
    float pcy = pl->position.y + (float)pl->height * 0.5f;
    float cam_x = pcx - (float)W * 0.5f;
    float cam_y = pcy - (float)H * 0.5f;
    float max_cx = (float)(w->width * 16 - W);
    float max_cy = (float)(w->height * 16 - H);
    if (cam_x < 0.0f) cam_x = 0.0f;
    if (cam_y < 0.0f) cam_y = 0.0f;
    if (max_cx > 0.0f && cam_x > max_cx) cam_x = max_cx;
    if (max_cy > 0.0f && cam_y > max_cy) cam_y = max_cy;

    int32_t tx0 = (int32_t)floorf(cam_x / 16.0f) - 1;
    int32_t ty0 = (int32_t)floorf(cam_y / 16.0f) - 1;
    int32_t ptx = (int32_t)(pcx / 16.0f);
    int32_t pty = (int32_t)(pcy / 16.0f);

    lum_br_env_meta_t *meta = &hv.h_meta[env_idx];
    meta->cam_x = cam_x;
    meta->cam_y = cam_y;
    meta->surface_px = (float)(sim->world.world_surface * 16.0);
    meta->rock_px = (float)(sim->world.rock_layer * 16.0);
    meta->underworld_px = (float)((sim->world.max_tiles_y - 230) * 16);
    meta->time_val = (float)sim->world.time;
    meta->tx0 = tx0;
    meta->ty0 = ty0;
    meta->day_time = sim->world.day_time ? 1 : 0;
    meta->bg_style = sim->world.bg_style;
    meta->n_ents = 0;

    lum_br_tile_t *tgrid = hv.h_tiles + (size_t)env_idx * (size_t)(gw * gh);
    lum_br_ent_t *ents = hv.h_ents + (size_t)env_idx * (size_t)LUM_BR_MAX_ENTS;
    int n_ents = 0;

    /* 1. Visible tile grid + tree canopies/branches */
    for (int gy = 0; gy < gh; gy++) {
        int32_t ty = ty0 + gy;
        for (int gx = 0; gx < gw; gx++) {
            int32_t tx = tx0 + gx;
            lum_br_tile_t *cell = &tgrid[gy * gw + gx];
            memset(cell, 0, sizeof(*cell));
            if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height) continue;

            size_t id = tr_tile_id(w, tx, ty);
            uint32_t bits = w->state[id].bits;
            uint8_t lr = 200, lg = 200, lb = 200;
            br_tile_light(sim, tx, ty, ptx, pty, &lr, &lg, &lb);
            cell->wlr = lr;
            cell->wlg = lg;
            cell->wlb = lb;

            uint16_t wt = w->wall_type[id];
            if (wt > 0 && wt < LUM_BR_WALL_CAP &&
                !(w->visibility && (w->visibility[id] & TR_VIS_WALL_INVISIBLE))) {
                int wfx = (int)((bits >> 17) & 15u) * 36;
                int wfy = (int)((bits >> 21) & 7u) * 36 + (int)((bits >> 15) & 3u) * 180;
                if (wfx == 0 && wfy == 0) { wfx = 36; wfy = 36; }
                cell->wall_type = wt;
                cell->wall_fx = (int16_t)wfx;
                cell->wall_fy = (int16_t)wfy;
                cell->flags |= LUM_BR_TF_HAS_WALL;
            }

            if ((bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED) &&
                !(w->visibility && (w->visibility[id] & TR_VIS_TILE_INVISIBLE))) {
                uint16_t t = w->tile_type[id];
                uint8_t tlr = lr, tlg = lg, tlb = lb;
                if (w->visibility && (w->visibility[id] & TR_VIS_TILE_FULLBRIGHT)) {
                    tlr = 255; tlg = 255; tlb = 255;
                }
                if (t == 4 || t == 215 || t == 17 || t == 77) {
                    tlr = (uint8_t)br_lit_floor(tlr, 235);
                    tlg = (uint8_t)br_lit_floor(tlg, 220);
                    tlb = (uint8_t)br_lit_floor(tlb, 200);
                }
                int fx = (int)w->state[id].frame_x;
                int fy = (int)w->state[id].frame_y;
                if (fx < 0 || fy < 0 ||
                    (fx == 0 && fy == 0 && t < 699 &&
                     sim->world.tile_solid[t] && !sim->world.tile_frame_important[t])) {
                    br_autotile_frame(w, sim, tx, ty, &fx, &fy);
                }
                if (t < 699 && sim->world.tile_frame[t] > 0) {
                    if (t == 17 || t == 77 || t == 133) fy += 38 * sim->world.tile_frame[t];
                    else if (t == 215 || t == 31 || t == 12) fy += 36 * sim->world.tile_frame[t];
                }
                uint8_t fl = LUM_BR_TF_ACTIVE;
                if ((bits >> 24) & 1u) fl |= LUM_BR_TF_HALF;
                if (t < 699 && sim->world.tile_solid[t]) fl |= LUM_BR_TF_SOLID;
                uint8_t slope = (uint8_t)((bits >> 25) & 7u);
                fl |= (uint8_t)((slope & 7u) << LUM_BR_TF_SLOPE_SH);

                cell->tile_type = t;
                cell->fx = (int16_t)fx;
                cell->fy = (int16_t)fy;
                cell->flags |= fl;
                cell->lr = tlr;
                cell->lg = tlg;
                cell->lb = tlb;

                if (t == 5 && fy >= 198) {
                    int style = (fy - 198) / 22;
                    int dx = (int)floorf((float)tx * 16.0f - cam_x);
                    int dy = (int)floorf((float)ty * 16.0f - cam_y);
                    if (fx == 22 && hv.tree_top_spr >= 0) {
                        br_push_ent(ents, &n_ents, W, H, hv.tree_top_spr,
                                    dx - 32, dy - 64, 80, 80,
                                    (style % 3) * 82, 0, 80, 80,
                                    0, tlr, tlg, tlb, 255, 0);
                    } else if (fx == 44 && hv.tree_branch_spr >= 0) {
                        br_push_ent(ents, &n_ents, W, H, hv.tree_branch_spr,
                                    dx - 24, dy - 12, 40, 40,
                                    0, (style % 3) * 42, 40, 40,
                                    0, tlr, tlg, tlb, 255, 0);
                    } else if (fx == 66 && hv.tree_branch_spr >= 0) {
                        br_push_ent(ents, &n_ents, W, H, hv.tree_branch_spr,
                                    dx, dy - 12, 40, 40,
                                    42, (style % 3) * 42, 40, 40,
                                    0, tlr, tlg, tlb, 255, 0);
                    }
                }
            }

            if (w->liquid && w->liquid[id].amount > 0) {
                cell->liq_amt = w->liquid[id].amount;
                cell->liq_type = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
                int has_above = (ty > 0 && w->liquid[tr_tile_id(w, tx, ty - 1)].amount > 0);
                int solid_above = (ty > 0 && br_tile_is_solid_at(w, sim, tx, ty - 1));
                if (!has_above && !solid_above) cell->flags |= LUM_BR_TF_LIQ_SURF;
            }
        }
    }

    /* 2. Dropped items */
    for (int i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        if (!it->active || it->type <= 0) continue;
        float cx = it->position.x + (float)it->width * 0.5f;
        float by = it->position.y + (float)it->height;
        uint8_t lr, lg, lb;
        br_tile_light(sim, (int32_t)(cx / 16.0f), (int32_t)((by - 4.0f) / 16.0f), ptx, pty, &lr, &lg, &lb);
        int ir = br_lit_floor(lr, 40), ig = br_lit_floor(lg, 40), ib = br_lit_floor(lb, 40);
        int32_t sid = (it->type < LUM_BR_ITEM_CAP) ? hv.item_spr[it->type] : -1;
        if (sid >= 0) {
            int sw = hv.spr_w[sid];
            int sh = hv.spr_h[sid];
            if (sh > 48) sh = 48;
            br_push_ent(ents, &n_ents, W, H, sid,
                        (int)(cx - (float)sw * 0.5f - cam_x), (int)(by - (float)sh - cam_y),
                        sw, sh, 0, 0, sw, sh, 0, ir, ig, ib, 255, 1);
        } else {
            br_push_ent(ents, &n_ents, W, H, -1,
                        (int)(cx - 4.0f - cam_x), (int)(by - 8.0f - cam_y),
                        8, 8, 0, 0, 8, 8, 0, 255 * ir / 255, 220 * ig / 255, 80 * ib / 255, 255, 1);
        }
    }

    /* 3. NPCs */
    for (int i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        if (!n->active || n->type <= 0) continue;
        float sc = n->scale > 0.0f ? n->scale : 1.0f;
        float cx = n->position.x + (float)n->width * 0.5f;
        uint8_t lr, lg, lb;
        br_tile_light(sim, (int32_t)(cx / 16.0f),
                      (int32_t)((n->position.y + (float)n->height * 0.5f) / 16.0f),
                      ptx, pty, &lr, &lg, &lb);
        int ir = lr, ig = lg, ib = lb;
        if (n->boss) {
            ir = br_lit_floor(ir, 90);
            ig = br_lit_floor(ig, 90);
            ib = br_lit_floor(ib, 90);
        }
        int tr_c = ir, tg_c = ig, tb_c = ib;
        if (n->color.r || n->color.g || n->color.b) {
            tr_c = tr_c * (int)n->color.r / 255;
            tg_c = tg_c * (int)n->color.g / 255;
            tb_c = tb_c * (int)n->color.b / 255;
        }
        int a = 255 - n->alpha;
        if (a < 40) a = 40;
        int32_t sid = (n->type < LUM_BR_NPC_CAP) ? hv.npc_spr[n->type] : -1;
        if (sid >= 0) {
            int spw = hv.spr_w[sid];
            int sph = hv.spr_h[sid];
            int fx = n->frame.x, fy = n->frame.y, fw = n->frame.w, fh = n->frame.h;
            if (fw <= 1 || fh <= 1 || fy + fh > sph) {
                int nfc = (n->type < 688 && sim->world.npc_frame_count[n->type] > 0)
                              ? sim->world.npc_frame_count[n->type] : 1;
                fh = sph / nfc;
                fw = spw;
                fx = 0;
                fy = (n->frame.y >= 0 && n->frame.y < nfc) ? n->frame.y * fh : 0;
            }
            int dw = (int)floorf((float)fw * sc + 0.5f);
            int dh = (int)floorf((float)fh * sc + 0.5f);
            float cy = n->position.y + (float)n->height - (float)dh * 0.5f + 4.0f + n->gfx_off_y;
            br_push_ent(ents, &n_ents, W, H, sid,
                        (int)floorf(cx - (float)dw * 0.5f - cam_x),
                        (int)floorf(cy - (float)dh * 0.5f - cam_y),
                        dw, dh, fx, fy, fw, fh,
                        n->sprite_direction == 1 ? 1u : 0u,
                        tr_c, tg_c, tb_c, a, 1);
            if (n->type == 50 && hv.crown_spr >= 0) {
                int cw = hv.spr_w[hv.crown_spr];
                int ch = hv.spr_h[hv.crown_spr];
                int cdw = (int)floorf((float)cw * sc + 0.5f);
                int cdh = (int)floorf((float)ch * sc + 0.5f);
                br_push_ent(ents, &n_ents, W, H, hv.crown_spr,
                            (int)floorf(cx - (float)cdw * 0.5f - cam_x),
                            (int)floorf(cy - (float)dh * 0.42f - (float)cdh * 0.5f - cam_y),
                            cdw, cdh, 0, 0, cw, ch, 0, ir, ig, ib, 255, 1);
            }
        } else {
            br_push_ent(ents, &n_ents, W, H, -1,
                        (int)(n->position.x - cam_x), (int)(n->position.y - cam_y),
                        n->width, n->height, 0, 0, n->width, n->height, 0,
                        n->town_npc ? 80 : 220, n->town_npc ? 190 : 70, 90, 255, 1);
        }
    }

    /* 4. Player */
    if (pl->active && !pl->dead) {
        const tr_tick_color_t white = {255, 255, 255, 255};
        int row = 0, bob = 0, arm_col = 2;
        if (pl->velocity.y != 0.0f) {
            row = 5;
        } else if (fabsf(pl->velocity.x) > 0.1f) {
            row = 6 + ((int)(fabsf(pl->position.x) * 0.12f)) % 14;
            if ((row >= 7 && row <= 9) || (row >= 14 && row <= 16)) bob = -2;
        }
        uint8_t flip = (pl->direction == -1) ? 1u : 0u;
        float dx = pcx - 20.0f - cam_x;
        float dy = pl->position.y + (float)pl->height - 56.0f + 4.0f + pl->gfx_off_y - cam_y;
        uint8_t lr, lg, lb;
        br_tile_light(sim, ptx, pty, ptx, pty, &lr, &lg, &lb);
        int ir = br_lit_floor(lr, 60), ig = br_lit_floor(lg, 60), ib = br_lit_floor(lb, 60);
        int a = pl->immune ? 255 - pl->immune_alpha : 255;
        if (a < 60) a = 60;

        if (!hv.has_atlas || hv.ply_spr[0] < 0) {
            br_push_ent(ents, &n_ents, W, H, -1,
                        (int)(pl->position.x - cam_x), (int)(pl->position.y - cam_y),
                        pl->width, pl->height, 0, 0, pl->width, pl->height, 0,
                        60, 180, 255, a, 1);
        } else {
            const tr_tick_item_t *held = (pl->selected_item >= 0 && pl->selected_item < 59)
                                             ? &pl->inventory[pl->selected_item] : NULL;
            if (pl->item_animation > 0 && held && held->type > 0 && pl->item_animation_max > 0) {
                float f = (float)pl->item_animation / (float)pl->item_animation_max;
                if (held->use_style == 1) arm_col = f > 0.666f ? 3 : (f > 0.333f ? 4 : 6);
                else arm_col = 5;
            } else if (row == 5) {
                arm_col = 3;
            }
            if (pl->legs > 0 && pl->legs < LUM_BR_ARMOR_CAP && hv.armor_legs_spr[pl->legs] >= 0) {
                br_push_player_cell(&hv, ents, &n_ents, hv.armor_legs_spr[pl->legs], 0, row, dx, dy, flip, white, ir, ig, ib, a);
            } else {
                br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[10], 0, row, dx, dy, flip, pl->skin_color, ir, ig, ib, a);
                br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[11], 0, row, dx, dy, flip, pl->pants_color, ir, ig, ib, a);
                br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[12], 0, row, dx, dy, flip, pl->shoe_color, ir, ig, ib, a);
            }
            br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[3], 0, 0, dx, dy + (float)bob, flip, pl->skin_color, ir, ig, ib, a);
            if (pl->body > 0 && pl->body < LUM_BR_ARMOR_CAP && hv.armor_body_spr[pl->body] >= 0) {
                br_push_player_cell(&hv, ents, &n_ents, hv.armor_body_spr[pl->body], 0, 0, dx, dy + (float)bob, flip, white, ir, ig, ib, a);
            } else {
                br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[4], 0, 0, dx, dy + (float)bob, flip, pl->under_shirt_color, ir, ig, ib, a);
                br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[6], 0, 0, dx, dy + (float)bob, flip, pl->shirt_color, ir, ig, ib, a);
            }
            br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[0], 0, row, dx, dy + (float)bob, flip, pl->skin_color, ir, ig, ib, a);
            br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[1], 0, row, dx, dy + (float)bob, flip, white, ir, ig, ib, a);
            br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[2], 0, row, dx, dy + (float)bob, flip, pl->eye_color, ir, ig, ib, a);
            if (pl->head > 0 && pl->head < LUM_BR_ARMOR_CAP && hv.armor_head_spr[pl->head] >= 0) {
                br_push_player_cell(&hv, ents, &n_ents, hv.armor_head_spr[pl->head], 0, row, dx, dy + (float)bob, flip, white, ir, ig, ib, a);
            } else if (pl->hair + 1 >= 0 && pl->hair + 1 < LUM_BR_HAIR_CAP) {
                br_push_player_cell(&hv, ents, &n_ents, hv.hair_spr[pl->hair + 1], 0, 0, dx, dy + (float)bob, flip, pl->hair_color, ir, ig, ib, a);
            }
            if (held && held->type > 0 && held->type < LUM_BR_ITEM_CAP && hv.item_spr[held->type] >= 0) {
                int32_t isid = hv.item_spr[held->type];
                int iw = hv.spr_w[isid], ih = hv.spr_h[isid];
                if (pl->item_animation > 0) {
                    int ix = (int)(pl->item_location.x - cam_x) - (flip ? iw : 0);
                    int iy = (int)(pl->item_location.y - cam_y) - ih;
                    br_push_ent(ents, &n_ents, W, H, isid, ix, iy, iw, ih, 0, 0, iw, ih, flip, ir, ig, ib, 255, 1);
                } else if (held->hold_style == 1) {
                    int hx = (int)(dx + (flip ? 10.0f : 30.0f)) - iw / 2;
                    int hy = (int)(dy + 28.0f + (float)bob) - (int)((float)ih * 0.7f);
                    br_push_ent(ents, &n_ents, W, H, isid, hx, hy, iw, ih, 0, 0, iw, ih, flip, 255, 240, 200, 255, 1);
                }
            }
            br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[7], arm_col, 0, dx, dy + (float)bob, flip, pl->skin_color, ir, ig, ib, a);
            if (pl->body > 0 && pl->body < LUM_BR_ARMOR_CAP && hv.armor_body_spr[pl->body] >= 0) {
                br_push_player_cell(&hv, ents, &n_ents, hv.armor_body_spr[pl->body], arm_col, 0, dx, dy + (float)bob, flip, white, ir, ig, ib, a);
            } else {
                br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[8], arm_col, 0, dx, dy + (float)bob, flip, pl->under_shirt_color, ir, ig, ib, a);
                br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[13], arm_col, 0, dx, dy + (float)bob, flip, pl->shirt_color, ir, ig, ib, a);
                br_push_player_cell(&hv, ents, &n_ents, hv.ply_spr[9], arm_col, 0, dx, dy + (float)bob, flip, pl->skin_color, ir, ig, ib, a);
            }
        }
    }

    /* 5. Projectiles */
    for (int i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        if (!p->active || p->type <= 0) continue;
        float cx = p->position.x + (float)p->width * 0.5f;
        float cy = p->position.y + (float)p->height * 0.5f + p->gfx_off_y;
        uint8_t lr, lg, lb;
        br_tile_light(sim, (int32_t)(cx / 16.0f), (int32_t)(cy / 16.0f), ptx, pty, &lr, &lg, &lb);
        int fl = p->light > 0.0f ? 210 : 90;
        int ir = br_lit_floor(lr, fl), ig = br_lit_floor(lg, fl), ib = br_lit_floor(lb, fl);
        int a = 255 - p->alpha;
        if (a < 30) a = 30;
        int32_t sid = (p->type < LUM_BR_PROJ_CAP) ? hv.proj_spr[p->type] : -1;
        if (sid >= 0) {
            int frames = tr_mt_proj_frames(p->type);
            if (frames < 1) frames = 1;
            int spw = hv.spr_w[sid];
            int fh = hv.spr_h[sid] / frames;
            float sc = p->scale > 0.0f ? p->scale : 1.0f;
            int dw = (int)floorf((float)spw * sc + 0.5f);
            int dh = (int)floorf((float)fh * sc + 0.5f);
            br_push_ent(ents, &n_ents, W, H, sid,
                        (int)floorf(cx - (float)dw * 0.5f - cam_x),
                        (int)floorf(cy - (float)dh * 0.5f - cam_y),
                        dw, dh, 0, (p->frame % frames) * fh, spw, fh,
                        p->sprite_direction == -1 ? 1u : 0u, ir, ig, ib, a, 1);
        } else {
            br_push_ent(ents, &n_ents, W, H, -1,
                        (int)(cx - 3.0f - cam_x), (int)(cy - 3.0f - cam_y),
                        6, 6, 0, 0, 6, 6, 0, 255, 240, 120, a, 1);
        }
    }

    meta->n_ents = n_ents;
}
