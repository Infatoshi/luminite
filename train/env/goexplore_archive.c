/* Standalone Go-Explore frontier archive and advance-only trajectory recycler gate. */
#include "goexplore_archive.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LUM_GE_AUTO_FRONTIER_K 6
#define LUM_GE_SHALLOW_WEIGHT 0.02f

typedef struct {
    lum_ge_key_t key;
    int eff_tier;
    int stage;
    float score;
    uint32_t visits;
    uint64_t last_used_seq;
    void *snap;
    size_t bytes;
} lum_ge_cell_t;

struct lum_ge_archive {
    lum_ge_cfg_t cfg;
    lum_ge_capture_fn cap_fn;
    lum_ge_free_fn free_fn;
    void *ctx;

    lum_ge_cell_t *cells;
    int count;
    int capacity;
    size_t ram_bytes;
    uint64_t rng_state;
    uint64_t seq;

    lum_ge_stats_t stats;
};

static uint64_t ge_xorshift64(uint64_t *s) {
    uint64_t x = *s;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *s = x;
    return x;
}

static double ge_rand01(uint64_t *s) {
    return (double)(ge_xorshift64(s) >> 11) * (1.0 / 9007199254740992.0);
}

static int ge_key_eq(lum_ge_key_t a, lum_ge_key_t b) {
    return a.world_slot == b.world_slot &&
           a.milestones == b.milestones &&
           a.sub_bucket == b.sub_bucket;
}

static int ge_find_cell(const lum_ge_archive_t *ar, lum_ge_key_t key) {
    for (int i = 0; i < ar->count; ++i) {
        if (ge_key_eq(ar->cells[i].key, key)) {
            return i;
        }
    }
    return -1;
}

static int ge_compute_max_tier(const lum_ge_archive_t *ar) {
    int mx = 0;
    for (int i = 0; i < ar->count; ++i) {
        if (ar->cells[i].eff_tier > mx) {
            mx = ar->cells[i].eff_tier;
        }
    }
    return mx;
}

static void ge_free_snap(const lum_ge_archive_t *ar, void *snap) {
    if (snap && ar->free_fn) {
        ar->free_fn(ar->ctx, snap);
    }
}

/* Pick lowest-tier, then oldest-visited (smallest last_used_seq) victim
 * whose eff_tier <= max_allowed_tier, skipping skip_idx (-1 if none). */
static int ge_pick_victim(const lum_ge_archive_t *ar, int max_allowed_tier, int skip_idx) {
    int best = -1;
    for (int i = 0; i < ar->count; ++i) {
        if (i == skip_idx) continue;
        const lum_ge_cell_t *c = &ar->cells[i];
        if (c->eff_tier > max_allowed_tier) continue;
        if (best < 0) {
            best = i;
            continue;
        }
        const lum_ge_cell_t *b = &ar->cells[best];
        if (c->eff_tier != b->eff_tier) {
            if (c->eff_tier < b->eff_tier) {
                best = i;
            }
            continue;
        }
        if (c->last_used_seq < b->last_used_seq) {
            best = i;
        }
    }
    return best;
}

/* Check whether evicting cells with eff_tier <= max_allowed_tier can satisfy
 * both count_limit and ram_limit. */
static int ge_can_make_room(const lum_ge_archive_t *ar,
                            int max_allowed_tier,
                            int skip_idx,
                            int need_slot,
                            size_t extra_bytes,
                            size_t freed_existing_bytes) {
    size_t eligible_bytes = 0;
    int eligible_cnt = 0;
    for (int i = 0; i < ar->count; ++i) {
        if (i == skip_idx) continue;
        if (ar->cells[i].eff_tier <= max_allowed_tier) {
            eligible_bytes += ar->cells[i].bytes;
            ++eligible_cnt;
        }
    }
    if (need_slot && (ar->count - eligible_cnt) >= ar->cfg.max_cells) {
        return 0;
    }
    size_t base_ram = ar->ram_bytes - freed_existing_bytes;
    if (base_ram > eligible_bytes) {
        if ((base_ram - eligible_bytes) + extra_bytes > ar->cfg.max_ram_bytes) {
            return 0;
        }
    } else {
        if (extra_bytes > ar->cfg.max_ram_bytes) {
            return 0;
        }
    }
    return 1;
}

static void ge_evict_idx(lum_ge_archive_t *ar, int idx) {
    lum_ge_cell_t *v = &ar->cells[idx];
    ge_free_snap(ar, v->snap);
    if (ar->ram_bytes >= v->bytes) {
        ar->ram_bytes -= v->bytes;
    } else {
        ar->ram_bytes = 0;
    }
    ar->cells[idx] = ar->cells[--ar->count];
    ++ar->stats.evictions;
}

lum_ge_archive_t *lum_ge_create(const lum_ge_cfg_t *cfg,
                                lum_ge_capture_fn cap,
                                lum_ge_free_fn fre,
                                void *ctx) {
    lum_ge_cfg_t c = cfg ? *cfg : lum_ge_cfg_default();
    if (c.max_cells <= 0) c.max_cells = 256;
    if (c.max_ram_bytes == 0) c.max_ram_bytes = (size_t)(4ULL << 30);
    if (c.decay <= 0.0f || c.decay > 1.0f) c.decay = 0.65f;
    if (c.p_archive < 0.0f) c.p_archive = 0.0f;
    if (c.p_archive > 1.0f) c.p_archive = 1.0f;

    lum_ge_archive_t *ar = (lum_ge_archive_t *)calloc(1, sizeof(*ar));
    if (!ar) return NULL;

    ar->cfg = c;
    ar->cap_fn = cap;
    ar->free_fn = fre;
    ar->ctx = ctx;
    ar->capacity = c.max_cells;
    ar->cells = (lum_ge_cell_t *)calloc((size_t)ar->capacity, sizeof(*ar->cells));
    if (!ar->cells) {
        free(ar);
        return NULL;
    }
    ar->rng_state = c.rng_seed ? (c.rng_seed ^ 0x9e3779b97f4a7c15ULL) : 0x517cc1b727220a95ULL;
    if (ar->rng_state == 0) ar->rng_state = 0x517cc1b727220a95ULL;
    return ar;
}

void lum_ge_destroy(lum_ge_archive_t *ar) {
    if (!ar) return;
    for (int i = 0; i < ar->count; ++i) {
        ge_free_snap(ar, ar->cells[i].snap);
    }
    free(ar->cells);
    free(ar);
}

int lum_ge_maybe_add(lum_ge_archive_t *ar, int env_idx, lum_ge_key_t key, float score) {
    if (!ar) return -1;
    int eff_tier = lum_ge_eff_tier(key.milestones, key.sub_bucket);
    int stage = lum_ge_stage(key.milestones);
    if (eff_tier < ar->cfg.min_tier_to_save) {
        return 0;
    }

    int idx = ge_find_cell(ar, key);
    if (idx >= 0) {
        if (!(score > ar->cells[idx].score)) {
            return 0;
        }
        size_t new_bytes = 0;
        void *new_snap = ar->cap_fn ? ar->cap_fn(ar->ctx, env_idx, &new_bytes) : NULL;
        if (ar->cap_fn && !new_snap) {
            return -1;
        }
        size_t old_bytes = ar->cells[idx].bytes;
        if (!ge_can_make_room(ar, eff_tier, idx, 0, new_bytes, old_bytes)) {
            ge_free_snap(ar, new_snap);
            return 0;
        }
        ge_free_snap(ar, ar->cells[idx].snap);
        ar->cells[idx].snap = NULL;
        ar->cells[idx].bytes = 0;
        ar->ram_bytes = (ar->ram_bytes >= old_bytes) ? (ar->ram_bytes - old_bytes) : 0;

        while (ar->ram_bytes + new_bytes > ar->cfg.max_ram_bytes) {
            int vic = ge_pick_victim(ar, eff_tier, idx);
            if (vic < 0) break;
            if (vic < idx) {
                /* Keep idx valid after swap-remove in ge_evict_idx. */
                int last = ar->count - 1;
                ge_evict_idx(ar, vic);
                if (idx == last) idx = vic;
            } else {
                ge_evict_idx(ar, vic);
            }
        }

        ar->cells[idx].snap = new_snap;
        ar->cells[idx].bytes = new_bytes;
        ar->cells[idx].score = score;
        ar->cells[idx].last_used_seq = ++ar->seq;
        ar->ram_bytes += new_bytes;
        ++ar->stats.adds;
        ar->stats.max_tier = ge_compute_max_tier(ar);
        return 1;
    }

    /* Pre-check slot availability before calling capture callback. */
    if (ar->count >= ar->cfg.max_cells && ge_pick_victim(ar, eff_tier, -1) < 0) {
        return 0;
    }

    size_t new_bytes = 0;
    void *new_snap = ar->cap_fn ? ar->cap_fn(ar->ctx, env_idx, &new_bytes) : NULL;
    if (ar->cap_fn && !new_snap) {
        return -1;
    }
    if (new_bytes > ar->cfg.max_ram_bytes ||
        !ge_can_make_room(ar, eff_tier, -1, ar->count >= ar->cfg.max_cells, new_bytes, 0)) {
        ge_free_snap(ar, new_snap);
        return 0;
    }

    while (ar->count >= ar->cfg.max_cells || ar->ram_bytes + new_bytes > ar->cfg.max_ram_bytes) {
        int vic = ge_pick_victim(ar, eff_tier, -1);
        if (vic < 0) {
            ge_free_snap(ar, new_snap);
            return 0;
        }
        ge_evict_idx(ar, vic);
    }

    lum_ge_cell_t *nc = &ar->cells[ar->count++];
    memset(nc, 0, sizeof(*nc));
    nc->key = key;
    nc->eff_tier = eff_tier;
    nc->stage = stage;
    nc->score = score;
    nc->visits = 0;
    nc->last_used_seq = ++ar->seq;
    nc->snap = new_snap;
    nc->bytes = new_bytes;

    ar->ram_bytes += new_bytes;
    ++ar->stats.adds;
    if (eff_tier > ar->stats.max_tier) {
        ar->stats.max_tier = eff_tier;
    }
    return 1;
}

void *lum_ge_sample(lum_ge_archive_t *ar, int *out_cell_idx, int *out_start_stage) {
    if (out_cell_idx) *out_cell_idx = -1;
    if (out_start_stage) *out_start_stage = 0;
    if (!ar || ar->count <= 0) return NULL;

    if (ar->cfg.p_archive <= 0.0f ||
        (ar->cfg.p_archive < 1.0f && ge_rand01(&ar->rng_state) >= (double)ar->cfg.p_archive)) {
        return NULL;
    }

    /* Collect distinct eff_tier values sorted descending. */
    int *tiers = (int *)malloc((size_t)ar->count * sizeof(int));
    double *tw = (double *)malloc((size_t)ar->count * sizeof(double));
    uint8_t *is_frontier = (uint8_t *)malloc((size_t)ar->count * sizeof(uint8_t));
    if (!tiers || !tw || !is_frontier) {
        free(tiers);
        free(tw);
        free(is_frontier);
        return NULL;
    }

    int nt = 0;
    for (int i = 0; i < ar->count; ++i) {
        int t = ar->cells[i].eff_tier;
        int found = 0;
        for (int j = 0; j < nt; ++j) {
            if (tiers[j] == t) {
                found = 1;
                break;
            }
        }
        if (!found) {
            tiers[nt++] = t;
        }
    }

    /* Insertion sort descending by tier. */
    for (int i = 1; i < nt; ++i) {
        int key_t = tiers[i];
        int j = i - 1;
        while (j >= 0 && tiers[j] < key_t) {
            tiers[j + 1] = tiers[j];
            --j;
        }
        tiers[j + 1] = key_t;
    }

    int has_explicit_frontier = 0;
    if (ar->cfg.frontier_min_tier > 0) {
        for (int j = 0; j < nt; ++j) {
            if (tiers[j] >= ar->cfg.frontier_min_tier) {
                has_explicit_frontier = 1;
                break;
            }
        }
    }

    double t_total = 0.0;
    int f_rank = 0;
    double decay = (double)ar->cfg.decay;
    for (int j = 0; j < nt; ++j) {
        int frontier_tier;
        if (ar->cfg.frontier_min_tier > 0) {
            frontier_tier = has_explicit_frontier ? (tiers[j] >= ar->cfg.frontier_min_tier) : 1;
        } else {
            frontier_tier = (j < LUM_GE_AUTO_FRONTIER_K);
        }
        is_frontier[j] = (uint8_t)(frontier_tier ? 1 : 0);
        tw[j] = frontier_tier ? pow(decay, (double)f_rank++) : (double)LUM_GE_SHALLOW_WEIGHT;
        t_total += tw[j];
    }

    double ut = ge_rand01(&ar->rng_state) * t_total;
    double t_acc = 0.0;
    int chosen_idx = 0;
    for (int j = 0; j < nt; ++j) {
        t_acc += tw[j];
        if (t_acc >= ut) {
            chosen_idx = j;
            break;
        }
    }
    int chosen_tier = tiers[chosen_idx];
    int chosen_frontier = is_frontier[chosen_idx];

    free(tiers);
    free(tw);
    free(is_frontier);

    double total = 0.0;
    int pick = -1;
    for (int i = 0; i < ar->count; ++i) {
        if (ar->cells[i].eff_tier != chosen_tier) continue;
        total += 1.0 / (1.0 + 0.5 * (double)ar->cells[i].visits);
        pick = i;
    }
    double u = ge_rand01(&ar->rng_state) * total;
    double acc = 0.0;
    for (int i = 0; i < ar->count; ++i) {
        if (ar->cells[i].eff_tier != chosen_tier) continue;
        acc += 1.0 / (1.0 + 0.5 * (double)ar->cells[i].visits);
        if (acc >= u) {
            pick = i;
            break;
        }
    }
    if (pick < 0) pick = 0;

    lum_ge_cell_t *cell = &ar->cells[pick];
    ++cell->visits;
    cell->last_used_seq = ++ar->seq;
    ++ar->stats.samples;
    if (chosen_frontier) {
        ++ar->stats.frontier_samples;
    }

    if (out_cell_idx) *out_cell_idx = pick;
    if (out_start_stage) *out_start_stage = cell->stage;
    return cell->snap;
}

int lum_ge_should_recycle(int start_stage, int end_stage, int min_stage) {
    return (end_stage > start_stage && end_stage >= min_stage) ? 1 : 0;
}

void lum_ge_set_p_archive(lum_ge_archive_t *ar, float p_archive) {
    if (!ar) return;
    if (p_archive < 0.0f) p_archive = 0.0f;
    if (p_archive > 1.0f) p_archive = 1.0f;
    ar->cfg.p_archive = p_archive;
}

void lum_ge_stats(const lum_ge_archive_t *ar, lum_ge_stats_t *out) {
    if (!ar || !out) return;
    *out = ar->stats;
    out->cells = ar->count;
    out->ram_bytes = ar->ram_bytes;
    out->max_tier = ge_compute_max_tier(ar);
}
