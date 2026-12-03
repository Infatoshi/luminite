/*
 * worldgen_scen: run the native 107-pass worldgen on any integer seed and
 * write a format-3 tick scenario checkpoint built from a template scenario.
 *
 *   worldgen_scen --template DIR --seed N --out DIR
 *                 [--boundary0 DIR] [--match-b107 DIR] [--compare-template 1]
 *
 * Worldgen: the standard capture's boundary 0 (the state WorldGen.GenerateWorld
 * hands pass 0: identity, Main/GenVars defaults and the static tile tables) is
 * loaded, its seed fields are swapped for N (identity effective and
 * worldfile seed, WorldGen._genRandSeed / _lastSeed, and GenVars.jungleHut =
 * new UnifiedRandom(seed).Next(5), the only seed-derived Prepare default, see
 * tr_worldgen_sim_apply_prepare_defaults), and passes [0, 107) run. Every
 * recorded oracle capture uses seed 12345, so a seed other than 12345 runs the
 * same verified pass code on inputs the oracle never saw.
 *
 * Scenario: the template (base-v2) is loaded, and the generated world
 * replaces
 *   - every tile (type, wall, liquid, visibility, frames, state bits),
 *   - every world_globals / generation_globals scalar that the worldgen
 *     schema binds (Main.spawnTileX/Y, worldSurface, rockLayer, dungeonX/Y,
 *     treeX, caveBackX, worldID, ...; same field names on both sides),
 *   - Main.chest (positions and items; items through Item.SetDefaults and
 *     Item.Prefix with the generated prefix),
 *   - the worldgen NPC slots (the Guide) position and home,
 *   - player 0 position at the new world spawn (Player.Spawn_SetPosition-
 *     AtWorldSpawn, recall.c).
 * Everything else (player inventory, time of day, RNG state, the identity
 * json) stays the template's. The identity json keeps the template's
 * requested_seed, so the tick checkpoint digest is not a claim about the
 * oracle: these scenarios are port-generated.
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "terraria/checkpoint.h"
#include "terraria/item/item.h"
#include "terraria/player/player.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_sim.h"
#include "terraria/unified_random.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_sim.h"

#include "../src/worldgen/schema_bind.inc"

#ifndef LUMINITE_ROOT
#define LUMINITE_ROOT "."
#endif

#define WS_ARENA ((size_t)3 * 1024 * 1024 * 1024)
#define WS_PATH 4096

typedef struct {
    char template_dir[WS_PATH];
    char boundary0[WS_PATH];
    char out_dir[WS_PATH];
    char match_b107[WS_PATH];
    int32_t seed;
    int have_seed;
    int compare_template;
    int place_player;
} ws_cfg_t;

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int copy_path(char *dst, const char *src)
{
    size_t n = strlen(src);
    if (n == 0 || n >= WS_PATH)
        return -1;
    memcpy(dst, src, n + 1);
    return 0;
}

static int parse_args(ws_cfg_t *c, int argc, char **argv)
{
    int i;
    memset(c, 0, sizeof(*c));
    c->place_player = 1;
    snprintf(c->boundary0, sizeof(c->boundary0), "%s",
             LUMINITE_ROOT "/out/cs/schema-v2-20260827/standard/capture-a/b000");
    for (i = 1; i < argc; i++) {
        const char *k = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!v) {
            fprintf(stderr, "%s needs a value\n", k);
            return 2;
        }
        if (strcmp(k, "--template") == 0) {
            if (copy_path(c->template_dir, v) != 0) return 2;
        } else if (strcmp(k, "--boundary0") == 0) {
            if (copy_path(c->boundary0, v) != 0) return 2;
        } else if (strcmp(k, "--out") == 0) {
            if (copy_path(c->out_dir, v) != 0) return 2;
        } else if (strcmp(k, "--match-b107") == 0) {
            if (copy_path(c->match_b107, v) != 0) return 2;
        } else if (strcmp(k, "--compare-template") == 0) {
            c->compare_template = atoi(v);
        } else if (strcmp(k, "--place-player") == 0) {
            c->place_player = atoi(v);
        } else if (strcmp(k, "--seed") == 0) {
            char *end = NULL;
            long s;
            errno = 0;
            s = strtol(v, &end, 10);
            if (errno || !end || *end || s < INT32_MIN || s > INT32_MAX) {
                fprintf(stderr, "bad --seed %s\n", v);
                return 2;
            }
            c->seed = (int32_t)s;
            c->have_seed = 1;
        } else {
            fprintf(stderr, "unknown argument %s\n", k);
            return 2;
        }
        i++;
    }
    if (!c->have_seed || !c->template_dir[0]) {
        fprintf(stderr, "usage: worldgen_scen --template DIR --seed N [--out DIR] "
                        "[--boundary0 DIR] [--match-b107 DIR] [--compare-template 1]\n");
        return 2;
    }
    /* No --out, --match-b107 or --compare-template: worldgen only. */
    return 0;
}

/* ---- worldgen ---------------------------------------------------------- */

static int run_worldgen(const ws_cfg_t *cfg, tr_worldgen_sim_t *wg, double *secs)
{
    tr_worldgen_identity_t id;
    tr_unified_random_t r;
    double t0;
    int rc;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(wg, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "worldgen init rc=%d\n", rc);
        return 1;
    }
    /* The transcript verifier is for oracle replays; a fresh seed has none. */
    wg->verify = false;
    rc = tr_worldgen_load_boundary(wg, cfg->boundary0);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "load boundary0 %s rc=%d\n", cfg->boundary0, rc);
        return 1;
    }
    wg->verify = false;
    if (wg->identity.effective_seed != 12345 || wg->identity.worldfile_seed != 12345
        || wg->gen_rand_seed != 12345 || wg->last_seed != 12345) {
        fprintf(stderr, "boundary0 is not the seed-12345 standard capture "
                        "(effective=%d worldfile=%d genRandSeed=%d lastSeed=%d)\n",
                (int)wg->identity.effective_seed, (int)wg->identity.worldfile_seed,
                (int)wg->gen_rand_seed, (int)wg->last_seed);
        return 1;
    }
    tr_urand_init(&r, 12345);
    if (wg->jungle_hut != (uint16_t)tr_urand_next_max(&r, 5)) {
        fprintf(stderr, "boundary0 jungleHut %u is not UnifiedRandom(12345).Next(5)\n",
                (unsigned)wg->jungle_hut);
        return 1;
    }
    /* Seed swap: WorldGen.GenerateWorld(seed) (WorldGen.cs, GenerateWorld)
     * sets _lastSeed / _genRandSeed and Main.ActiveWorldFileData.Seed;
     * GenVars.jungleHut is the Prepare default from UnifiedRandom(seed). */
    wg->identity.effective_seed = cfg->seed;
    wg->identity.worldfile_seed = cfg->seed;
    wg->gen_rand_seed = cfg->seed;
    wg->last_seed = cfg->seed;
    tr_urand_init(&r, cfg->seed);
    wg->jungle_hut = (uint16_t)tr_urand_next_max(&r, 5);

    t0 = now_s();
    rc = tr_worldgen_run_range(wg, 0, 107);
    *secs = now_s() - t0;
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL worldgen seed=%d pass=%d (%s) rc=%d\n", (int)cfg->seed,
                (int)wg->last_pass_id,
                tr_worldgen_pass_info(wg->last_pass_id)
                    ? tr_worldgen_pass_info(wg->last_pass_id)->name : "?",
                rc);
        return 1;
    }
    return 0;
}

/* ---- template value helpers -------------------------------------------- */

static tr_ck_field_t *sec_field(tr_tick_checkpoint_t *ck, int bin, const char *name)
{
    tr_ck_section_t *sec = &ck->bin_section[bin];
    int32_t i;
    for (i = 0; i < sec->field_count; i++)
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    return NULL;
}

static tr_ck_value_t *obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT)
        return NULL;
    for (i = 0; i < obj->n; i++)
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    return NULL;
}

static tr_ck_value_t *unwrap(tr_ck_value_t *v)
{
    if (v && v->kind == TR_CK_KIND_NULLABLE)
        v = v->u.inner;
    if (!v || v->kind != TR_CK_KIND_OBJECT)
        return NULL;
    return v;
}

static const uint8_t *wg_base(const tr_worldgen_sim_t *wg)
{
    return (const uint8_t *)wg;
}

/* Write one schema-bound scalar from the worldgen sim into the template
 * value. Returns 1 when the value changed, 0 when equal, -1 on a kind the
 * row cannot carry. */
static int put_scalar(tr_ck_value_t *v, const sb_row_t *row, const tr_worldgen_sim_t *wg)
{
    const uint8_t *p = wg_base(wg) + row->offset;
    switch (row->kind) {
    case SB_BOOL: {
        bool b;
        memcpy(&b, p, sizeof(b));
        if (v->kind != TR_CK_KIND_BOOL) return -1;
        if ((v->b != 0) == b) return 0;
        v->b = b ? 1 : 0;
        return 1;
    }
    case SB_I32: {
        int32_t x;
        memcpy(&x, p, sizeof(x));
        if (v->kind != TR_CK_KIND_I32) return -1;
        if (v->u.i32 == x) return 0;
        v->u.i32 = x;
        return 1;
    }
    case SB_U16: {
        uint16_t x;
        memcpy(&x, p, sizeof(x));
        if (v->kind != TR_CK_KIND_U16) return -1;
        if (v->u.u16 == x) return 0;
        v->u.u16 = x;
        return 1;
    }
    case SB_F32: {
        float x;
        memcpy(&x, p, sizeof(x));
        if (v->kind != TR_CK_KIND_F32) return -1;
        if (memcmp(&v->u.f32, &x, sizeof(x)) == 0) return 0;
        v->u.f32 = x;
        return 1;
    }
    case SB_F64: {
        double x;
        memcpy(&x, p, sizeof(x));
        if (v->kind != TR_CK_KIND_F64) return -1;
        if (memcmp(&v->u.f64, &x, sizeof(x)) == 0) return 0;
        v->u.f64 = x;
        return 1;
    }
    case SB_I32_ARR: {
        int32_t j;
        int changed = 0;
        if (v->kind != TR_CK_KIND_ARRAY || v->n != (int32_t)row->count) return -1;
        for (j = 0; j < v->n; j++) {
            int32_t x;
            tr_ck_value_t *e = &v->u.seq.items[j];
            memcpy(&x, p + (size_t)j * sizeof(int32_t), sizeof(x));
            if (e->kind != TR_CK_KIND_I32) return -1;
            if (e->u.i32 != x) {
                e->u.i32 = x;
                changed = 1;
            }
        }
        return changed;
    }
    default:
        return -1;
    }
}

/* Globals the template scenario builder sets after worldgen: on seed 12345
 * these differ between the oracle's b107 capture and base-v2 (worldgen_scen
 * --seed 12345 --compare-template 1 lists them when this table is emptied),
 * so the template's values stay. WorldGen.generatingWorld is false once
 * generation ends. */
static const char *const k_scenario_owned[] = {
    "Main.hellBackStyle", "Main.iceBackStyle", "Main.jungleBackStyle",
    "Main.numClouds", "Main.slimeRainTime", "Main.windSpeedCurrent",
    "Main.windSpeedTarget", "Main.worldID", "WorldGen.SavedOreTiers.Gold",
    "WorldGen.generatingWorld",
};

static int scenario_owned(const char *name)
{
    size_t i;
    for (i = 0; i < sizeof(k_scenario_owned) / sizeof(k_scenario_owned[0]); i++)
        if (strcmp(name, k_scenario_owned[i]) == 0)
            return 1;
    return 0;
}

static void scalar_str(const tr_ck_value_t *v, char *out, size_t cap)
{
    switch (v->kind) {
    case TR_CK_KIND_BOOL: snprintf(out, cap, "%d", v->b ? 1 : 0); break;
    case TR_CK_KIND_I32: snprintf(out, cap, "%d", (int)v->u.i32); break;
    case TR_CK_KIND_U16: snprintf(out, cap, "%u", (unsigned)v->u.u16); break;
    case TR_CK_KIND_F32: snprintf(out, cap, "%.9g", (double)v->u.f32); break;
    case TR_CK_KIND_F64: snprintf(out, cap, "%.17g", v->u.f64); break;
    case TR_CK_KIND_ARRAY:
        if (v->n > 0 && v->u.seq.items[0].kind == TR_CK_KIND_I32)
            snprintf(out, cap, "[%d,...]", (int)v->u.seq.items[0].u.i32);
        else
            snprintf(out, cap, "[n=%d]", (int)v->n);
        break;
    default: snprintf(out, cap, "kind%d", (int)v->kind); break;
    }
}

static int apply_globals(tr_tick_checkpoint_t *ck, const tr_worldgen_sim_t *wg, int verbose,
                         int *n_changed)
{
    int32_t i;
    int applied = 0;
    *n_changed = 0;
    for (i = 0; i < (int32_t)(sizeof(k_schema_bind) / sizeof(k_schema_bind[0])); i++) {
        const sb_row_t *row = &k_schema_bind[i];
        tr_ck_field_t *f;
        int r;
        if (row->section > 1)
            continue;
        if (row->kind != SB_BOOL && row->kind != SB_I32 && row->kind != SB_U16
            && row->kind != SB_F32 && row->kind != SB_F64 && row->kind != SB_I32_ARR)
            continue;
        if (scenario_owned(row->name))
            continue;
        f = sec_field(ck, row->section, row->name);
        if (!f)
            continue;
        {
            char before[64];
            char after[64];
            scalar_str(&f->value, before, sizeof(before));
            r = put_scalar(&f->value, row, wg);
            scalar_str(&f->value, after, sizeof(after));
            if (r < 0) {
                fprintf(stderr, "global %s: template kind %d does not carry worldgen kind %d\n",
                        row->name, (int)f->value.kind, (int)row->kind);
                return -1;
            }
            applied++;
            if (r > 0) {
                (*n_changed)++;
                if (verbose)
                    printf("  global changed: %s template=%s generated=%s\n", row->name,
                           before, after);
            }
        }
    }
    return applied;
}

/* ---- deep copy (heap) of a template value ------------------------------ */

static void *xcalloc(size_t n, size_t sz)
{
    void *p = calloc(n ? n : 1, sz);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

static void deep_copy(tr_ck_value_t *dst, const tr_ck_value_t *src)
{
    int32_t i;
    *dst = *src;
    switch (src->kind) {
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        if (src->u.seq.items && src->n > 0) {
            dst->u.seq.items = (tr_ck_value_t *)xcalloc((size_t)src->n, sizeof(tr_ck_value_t));
            for (i = 0; i < src->n; i++)
                deep_copy(&dst->u.seq.items[i], &src->u.seq.items[i]);
        }
        break;
    case TR_CK_KIND_DICT:
        if (src->n > 0) {
            dst->u.dict.keys = (tr_ck_value_t *)xcalloc((size_t)src->n, sizeof(tr_ck_value_t));
            dst->u.dict.vals = (tr_ck_value_t *)xcalloc((size_t)src->n, sizeof(tr_ck_value_t));
            for (i = 0; i < src->n; i++) {
                deep_copy(&dst->u.dict.keys[i], &src->u.dict.keys[i]);
                deep_copy(&dst->u.dict.vals[i], &src->u.dict.vals[i]);
            }
        }
        break;
    case TR_CK_KIND_OBJECT:
        if (src->n > 0) {
            dst->u.object.fields = (tr_ck_value_t *)xcalloc((size_t)src->n,
                                                            sizeof(tr_ck_value_t));
            for (i = 0; i < src->n; i++)
                deep_copy(&dst->u.object.fields[i], &src->u.object.fields[i]);
        }
        break;
    case TR_CK_KIND_NULLABLE:
        if (src->u.inner) {
            dst->u.inner = (tr_ck_value_t *)xcalloc(1, sizeof(tr_ck_value_t));
            deep_copy(dst->u.inner, src->u.inner);
        }
        break;
    default:
        break;
    }
}

/* ---- chests ------------------------------------------------------------- */

/* Main.chest from the worldgen workspace. Slots the generated world leaves
 * empty become null (the template's null representation); occupied slots
 * reuse the template object at that index or a deep copy of the first
 * template chest. Items go through Item.SetDefaults and Item.Prefix
 * (tr_item_set_defaults / tr_item_prefix) and are written with
 * tr_tick_sim_store_item_object, so every Item field is the generated
 * item's, not the template's. Returns the generated chest count. */
static int apply_chests(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                        const tr_worldgen_sim_t *wg, int verbose, int32_t *n_changed)
{
    tr_ck_field_t *f = sec_field(ck, 3, "Main.chest");
    tr_ck_value_t *arr;
    tr_ck_value_t null_elem;
    tr_ck_value_t *tmpl = NULL;
    tr_ck_value_t tmpl_elem;
    int have_null = 0;
    int32_t i;
    int32_t count = 0;
    *n_changed = 0;

    if (!f || f->value.kind != TR_CK_KIND_ARRAY) {
        fprintf(stderr, "template has no Main.chest array\n");
        return -1;
    }
    if (!wg->chests) {
        fprintf(stderr, "worldgen chest workspace missing\n");
        return -1;
    }
    arr = &f->value;
    if (arr->n != TR_WG_CHEST_CAP) {
        fprintf(stderr, "template Main.chest length %d != %d\n", (int)arr->n,
                (int)TR_WG_CHEST_CAP);
        return -1;
    }
    memset(&null_elem, 0, sizeof(null_elem));
    memset(&tmpl_elem, 0, sizeof(tmpl_elem));
    for (i = 0; i < arr->n; i++) {
        tr_ck_value_t *e = &arr->u.seq.items[i];
        if (!have_null && !unwrap(e)) {
            null_elem = *e;
            if (null_elem.kind == TR_CK_KIND_NULLABLE)
                null_elem.u.inner = NULL;
            have_null = 1;
        }
        if (!tmpl && unwrap(e)) {
            tmpl = unwrap(e);
            tmpl_elem = *e;
        }
    }
    if (!tmpl || !have_null) {
        fprintf(stderr, "template Main.chest needs one chest and one null slot\n");
        return -1;
    }
    /* Freeze the template chest before any slot is rewritten. */
    {
        tr_ck_value_t *frozen = (tr_ck_value_t *)xcalloc(1, sizeof(*frozen));
        deep_copy(frozen, tmpl);
        tmpl = frozen;
    }
    for (i = 0; i < arr->n; i++) {
        const tr_worldgen_chest_slot_t *gc = &wg->chests->chests[i];
        tr_ck_value_t *e = &arr->u.seq.items[i];
        tr_ck_value_t *obj = unwrap(e);
        tr_ck_value_t *v;
        tr_ck_value_t *items;
        int32_t j;

        if (!gc->occupied) {
            if (obj) {
                *e = null_elem;
                (*n_changed)++;
            }
            continue;
        }
        count++;
        if (!obj) {
            tr_ck_value_t *o = (tr_ck_value_t *)xcalloc(1, sizeof(*o));
            deep_copy(o, tmpl);
            if (tmpl_elem.kind == TR_CK_KIND_NULLABLE) {
                *e = tmpl_elem;
                e->u.inner = o;
            } else {
                *e = *o;
            }
            obj = unwrap(e);
            (*n_changed)++;
        }
        v = obj_field(obj, "x");
        if (!v || v->kind != TR_CK_KIND_I32) return -1;
        if (v->u.i32 != gc->x) (*n_changed)++;
        v->u.i32 = gc->x;
        v = obj_field(obj, "y");
        if (!v || v->kind != TR_CK_KIND_I32) return -1;
        v->u.i32 = gc->y;
        v = obj_field(obj, "frameCounter");
        if (v && v->kind == TR_CK_KIND_I32) v->u.i32 = 0;
        v = obj_field(obj, "eatingAnimationTime");
        if (v && v->kind == TR_CK_KIND_I32) v->u.i32 = 0;
        v = obj_field(obj, "frame");
        if (v && v->kind == TR_CK_KIND_I32) v->u.i32 = 0;
        v = obj_field(obj, "name");
        if (v && v->kind == TR_CK_KIND_STRING && v->u.str.len != 0) {
            fprintf(stderr, "template chest name is not empty\n");
            return -1;
        }
        items = obj_field(obj, "item");
        if (items && items->kind == TR_CK_KIND_NULLABLE) items = items->u.inner;
        if (!items || items->kind != TR_CK_KIND_ARRAY || items->n != TR_WG_CHEST_ITEMS) {
            fprintf(stderr, "Main.chest[%d].item is not Item[40]\n", (int)i);
            return -1;
        }
        for (j = 0; j < items->n; j++) {
            const tr_worldgen_chest_item_t *gi = &gc->item[j];
            tr_ck_value_t *io = unwrap(&items->u.seq.items[j]);
            tr_tick_item_t it;
            int32_t old_type = 0, old_stack = 0, old_prefix = 0;
            int rc;
            if (!io) {
                fprintf(stderr, "Main.chest[%d].item[%d] is null\n", (int)i, (int)j);
                return -1;
            }
            v = obj_field(io, "type");
            if (v && v->kind == TR_CK_KIND_I32) old_type = v->u.i32;
            v = obj_field(io, "stack");
            if (v && v->kind == TR_CK_KIND_I32) old_stack = v->u.i32;
            v = obj_field(io, "prefix");
            if (v && v->kind == TR_CK_KIND_I32) old_prefix = v->u.i32;
            else if (v && v->kind == TR_CK_KIND_U8) old_prefix = v->u8v;
            if (old_type == gi->type && old_stack == gi->stack && old_prefix == gi->prefix)
                continue;
            rc = tr_tick_sim_load_item_object(sim, io, &it);
            if (rc == TR_TICK_OK) {
                if (gi->type > 0 && gi->stack > 0) {
                    rc = tr_item_set_defaults(sim, &it, gi->type);
                    if (rc == TR_TICK_OK)
                        rc = tr_item_prefix(sim, &it, gi->prefix);
                    it.stack = gi->stack;
                } else {
                    tr_item_construct_new(&it);
                }
            }
            if (rc == TR_TICK_OK)
                rc = tr_tick_sim_store_item_object(sim, &it, io);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "Main.chest[%d].item[%d] type=%d prefix=%d: %s\n", (int)i,
                        (int)j, (int)gi->type, (int)gi->prefix, sim->err);
                return -1;
            }
            (*n_changed)++;
            if (verbose > 1)
                printf("  chest %d item %d: %d/%d/%d -> %d/%d/%d\n", (int)i, (int)j,
                       (int)old_type, (int)old_stack, (int)old_prefix, (int)gi->type,
                       (int)gi->stack, (int)gi->prefix);
        }
    }
    tr_tick_collections_touch(ck, "Main.chest");
    return count;
}

/* ---- NPCs ---------------------------------------------------------------- */

/* The template scenario's NPC set is its contract (base-v2: the worldgen
 * Old Man and Guide are gone and one Blue Slime stands by the player), so
 * the worldgen NPC slots are not imported. Template NPCs, ground items and
 * projectiles move with the player: each keeps its offset from player 0.
 * Homes (homeTileX/Y) are tiles and move by the whole-tile part of the
 * offset when they are set. */
static int translate_entities(tr_tick_sim_t *sim, float dx, float dy, int verbose,
                              int32_t *moved)
{
    int32_t i;
    *moved = 0;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        tr_tick_npc_t *n = &sim->npcs[i];
        if (!n->active)
            continue;
        if (verbose)
            printf("  template npc %d type %d pos (%.1f,%.1f) home (%d,%d)\n", (int)i,
                   (int)n->type, (double)n->position.x, (double)n->position.y,
                   (int)n->home_tile_x, (int)n->home_tile_y);
        if (n->home_tile_x >= 0 || n->home_tile_y >= 0) {
            fprintf(stderr, "template npc %d has a home; translation is defined only for "
                            "homeless NPCs\n", (int)i);
            return -1;
        }
        n->position.x += dx;
        n->position.y += dy;
        n->old_position.x += dx;
        n->old_position.y += dy;
        (*moved)++;
    }
    for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        tr_tick_item_t *it = &sim->items[i];
        if (!it->active)
            continue;
        it->position.x += dx;
        it->position.y += dy;
        it->old_position.x += dx;
        it->old_position.y += dy;
        (*moved)++;
    }
    for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        if (sim->projectiles[i].active) {
            fprintf(stderr, "template projectile %d is active; not translated\n", (int)i);
            return -1;
        }
    }
    return 0;
}

/* ---- tiles --------------------------------------------------------------- */

static int64_t copy_tiles(tr_tick_checkpoint_t *ck, const tr_world_t *src)
{
    tr_world_t *w = &ck->world;
    size_t n;
    size_t id;
    int64_t diff = 0;
    int32_t cx, cy;
    if (w->width != src->width || w->height != src->height) {
        fprintf(stderr, "template world %dx%d != generated %dx%d\n", (int)w->width,
                (int)w->height, (int)src->width, (int)src->height);
        return -1;
    }
    n = (size_t)w->width * (size_t)w->height;
    for (id = 0; id < n; id++) {
        if (w->tile_type[id] != src->tile_type[id] || w->wall_type[id] != src->wall_type[id]
            || w->liquid[id].amount != src->liquid[id].amount
            || w->liquid[id].flags != src->liquid[id].flags
            || w->visibility[id] != src->visibility[id]
            || w->state[id].frame_x != src->state[id].frame_x
            || w->state[id].frame_y != src->state[id].frame_y
            || w->state[id].bits != src->state[id].bits)
            diff++;
    }
    memcpy(w->tile_type, src->tile_type, n * sizeof(*w->tile_type));
    memcpy(w->wall_type, src->wall_type, n * sizeof(*w->wall_type));
    memcpy(w->liquid, src->liquid, n * sizeof(*w->liquid));
    memcpy(w->visibility, src->visibility, n * sizeof(*w->visibility));
    memcpy(w->state, src->state, n * sizeof(*w->state));
    for (cx = 0; cx < ck->chunk_count_x; cx++)
        for (cy = 0; cy < ck->chunk_count_y; cy++)
            tr_tick_mark_tile_dirty(ck, cx * ck->chunk_size, cy * ck->chunk_size);
    return diff;
}

/* Content-addressed tile chunks (tick_tape write_dump_chunks):
 * write_mutated records chunk hashes but does not persist chunk files. */
static int write_chunks(tr_tick_checkpoint_t *ck, const char *store)
{
    static uint8_t buf[(size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE
                       * (size_t)TR_CK_TILE_BYTES];
    int32_t i;
    if (mkdir(store, 0755) != 0 && errno != EEXIST)
        return -1;
    for (i = 0; i < ck->chunk_count; i++) {
        tr_ck_chunk_t *ch = &ck->chunks[i];
        char path[WS_PATH + 80];
        struct stat st;
        FILE *fp;
        int32_t x, y;
        size_t o = 0;
        size_t want = (size_t)ch->width * (size_t)ch->height * (size_t)TR_CK_TILE_BYTES;
        if (want > sizeof(buf) || ch->digest_hex[0] == 0)
            return -1;
        snprintf(path, sizeof(path), "%s/%s", store, ch->digest_hex);
        if (stat(path, &st) == 0 && (size_t)st.st_size == want)
            continue; /* content-addressed: same name, same bytes */
        for (x = 0; x < ch->width; x++)
            for (y = 0; y < ch->height; y++) {
                tr_tile_encode(&ck->world, tr_tile_id(&ck->world, ch->x + x, ch->y + y),
                               buf + o);
                o += (size_t)TR_TILE_RECORD_BYTES;
            }
        fp = fopen(path, "wb");
        if (!fp)
            return -1;
        if (fwrite(buf, 1, o, fp) != o) {
            fclose(fp);
            return -1;
        }
        fclose(fp);
    }
    return 0;
}

static int32_t count_template_chests(tr_tick_checkpoint_t *ck)
{
    tr_ck_field_t *f = sec_field(ck, 3, "Main.chest");
    int32_t i, n = 0;
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return -1;
    for (i = 0; i < f->value.n; i++)
        if (unwrap(&f->value.u.seq.items[i]))
            n++;
    return n;
}

int main(int argc, char **argv)
{
    ws_cfg_t cfg;
    static tr_worldgen_sim_t wg;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim;
    tr_ck_arena_t arena;
    void *mem;
    char err[512];
    double wg_s = 0.0, t0, total0 = now_s();
    int rc;
    int n_globals, n_globals_changed;
    int32_t chests, chest_changes, npcs_moved, tmpl_chests;
    int64_t tile_diff;
    tr_tick_player_t *p;

    rc = parse_args(&cfg, argc, argv);
    if (rc)
        return rc;

    if (run_worldgen(&cfg, &wg, &wg_s) != 0)
        return 1;
    printf("worldgen seed=%d passes=107 wall_s=%.2f spawn=(%d,%d) worldSurface=%.1f "
           "rockLayer=%.1f dungeon=(%d,%d) crimson=%d\n",
           (int)cfg.seed, wg_s, (int)wg.spawn_tile_x, (int)wg.spawn_tile_y,
           wg.main_world_surface, wg.main_rock_layer, (int)wg.main_dungeon_x,
           (int)wg.main_dungeon_y, wg.crimson ? 1 : 0);
    fflush(stdout);
    if (cfg.match_b107[0]) {
        rc = tr_worldgen_match_boundary(&wg, cfg.match_b107, stderr);
        printf("match_b107 %s\n", rc == TR_WG_OK ? "PASS" : "FAIL");
        if (rc != TR_WG_OK)
            return 1;
    }
    if (!cfg.out_dir[0] && !cfg.compare_template)
        return 0;

    mem = malloc(WS_ARENA);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!mem || !sim)
        return 1;
    tr_ck_arena_init(&arena, mem, WS_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    t0 = now_s();
    err[0] = 0;
    rc = tr_tick_checkpoint_load(cfg.template_dir, &arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "template load rc=%d %s\n", rc, err);
        return 1;
    }
    tmpl_chests = count_template_chests(&ck);

    tile_diff = copy_tiles(&ck, wg.world);
    if (tile_diff < 0)
        return 1;
    n_globals = apply_globals(&ck, &wg, cfg.compare_template, &n_globals_changed);
    if (n_globals < 0)
        return 1;
    rc = tr_tick_sim_load(sim, &ck);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim load failed %s\n", sim->err);
        return 1;
    }
    chests = apply_chests(sim, &ck, &wg, cfg.compare_template ? 2 : 0, &chest_changes);
    if (chests < 0)
        return 1;
    rc = tr_tick_sim_chest_load(sim);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "chest reload failed %s\n", sim->err);
        return 1;
    }
    if (sim->player_count < 1 || !sim->players[0].active) {
        fprintf(stderr, "template has no local player\n");
        return 1;
    }
    p = &sim->players[0];
    {
        float ox = p->position.x, oy = p->position.y;
        rc = cfg.place_player ? tr_player_place_at_world_spawn(sim, 0) : TR_TICK_OK;
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "player spawn failed %s\n", sim->err);
            return 1;
        }
        /* The template builder's convention (base-v2: oldPosition equals
         * position, byte-checked by the seed-12345 self-check), not
         * Player.Spawn's position.y - 1. */
        p->old_position = p->position;
        printf("player0 position (%.1f,%.1f) -> (%.1f,%.1f)\n", (double)ox, (double)oy,
               (double)p->position.x, (double)p->position.y);
        if (translate_entities(sim, p->position.x - ox, p->position.y - oy,
                               cfg.compare_template, &npcs_moved) != 0)
            return 1;
    }
    printf("template tiles_changed=%lld globals_applied=%d globals_changed=%d "
           "chests=%d (template %d) chest_writes=%d npcs_moved=%d\n",
           (long long)tile_diff, n_globals, n_globals_changed, (int)chests, (int)tmpl_chests,
           (int)chest_changes, (int)npcs_moved);
    if (!cfg.out_dir[0])
        return 0;

    /* write_mutated repacks every Main.player slot: give each lazily kept
     * slot its own tree (and its own whoAmI) first, or shared-tree slots
     * pack the prototype's whoAmI. */
    {
        int32_t pi;
        for (pi = 0; pi < ck.players.count; pi++) {
            if (tr_tick_player_pool_decode(&ck, pi) != TR_CK_OK
                || tr_tick_player_pool_materialize(&ck, pi) != TR_CK_OK) {
                fprintf(stderr, "player slot %d decode failed\n", (int)pi);
                return 1;
            }
        }
    }
    rc = tr_tick_sim_store(sim, &ck);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim store failed %s\n", sim->err);
        return 1;
    }
    err[0] = 0;
    rc = tr_tick_checkpoint_recompute_root(&ck, &arena, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "recompute root rc=%d %s\n", rc, err);
        return 1;
    }
    {
        char store[WS_PATH + 16];
        if (mkdir(cfg.out_dir, 0755) != 0 && errno != EEXIST) {
            fprintf(stderr, "mkdir %s: %s\n", cfg.out_dir, strerror(errno));
            return 1;
        }
        snprintf(store, sizeof(store), "%s/store", cfg.out_dir);
        if (write_chunks(&ck, store) != 0) {
            fprintf(stderr, "write chunks failed\n");
            return 1;
        }
        if (strlen(store) >= sizeof(ck.chunk_store))
            return 1;
        memcpy(ck.chunk_store, store, strlen(store) + 1);
        {
            char scen[WS_PATH + 16];
            snprintf(scen, sizeof(scen), "%s/scenario", cfg.out_dir);
            err[0] = 0;
            rc = tr_tick_checkpoint_write_mutated(&ck, scen, &arena, err, sizeof(err));
            if (rc != TR_CK_OK) {
                fprintf(stderr, "write scenario rc=%d %s\n", rc, err);
                return 1;
            }
            printf("wrote %s root=%s scen_wall_s=%.2f total_wall_s=%.2f\n", scen, ck.root_hex,
                   now_s() - t0, now_s() - total0);
        }
    }
    return 0;
}
