#include "terraria/tick_sim.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void tr_tick_sim_init(tr_tick_sim_t *sim)
{
    if (!sim) return;
    memset(sim, 0, sizeof(*sim));
    tr_rng_stream_init(&sim->main_rand, TR_RNG_STREAM_MAIN);
    tr_rng_stream_init(&sim->gen_rand, TR_RNG_STREAM_GEN);
}

int tr_tick_sim_fail(tr_tick_sim_t *sim, int code, const char *fmt, ...)
{
    if (sim && sim->err[0] == 0 && fmt) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(sim->err, sizeof(sim->err), fmt, ap);
        va_end(ap);
    }
    return code;
}

static tr_ck_field_t *find_field_mut(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name) return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

tr_ck_field_t *tr_tick_sim_section_field(tr_tick_sim_t *sim, int section, const char *name)
{
    if (!sim || !sim->ck || !name) return NULL;
    if (section < 0 || section >= TR_TICK_BIN_SECTION_COUNT) return NULL;
    return find_field_mut(&sim->ck->bin_section[section], name);
}

tr_ck_value_t *tr_tick_sim_field_value(tr_tick_sim_t *sim, int section, const char *name)
{
    tr_ck_field_t *f = tr_tick_sim_section_field(sim, section, name);
    if (!f) return NULL;
    return &f->value;
}

tr_ck_value_t *tr_tick_sim_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name) return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int store_urand(tr_ck_value_t *v, const tr_unified_random_t *u)
{
    int32_t i;
    int got_seed = 0, got_i = 0, got_p = 0;
    if (!v || v->kind != TR_CK_KIND_OBJECT || !u) return -1;
    for (i = 0; i < v->n; i++) {
        const char *name = v->u.object.names[i];
        tr_ck_value_t *f = &v->u.object.fields[i];
        if (!name) continue;
        if (strcmp(name, "SeedArray") == 0) {
            int32_t k;
            if (f->kind != TR_CK_KIND_ARRAY || f->n != 56) return -1;
            for (k = 0; k < 56; k++) {
                if (f->u.seq.items[k].kind != TR_CK_KIND_I32) return -1;
                f->u.seq.items[k].u.i32 = u->r.seed_array[k];
            }
            got_seed = 1;
        } else if (strcmp(name, "inext") == 0) {
            if (f->kind != TR_CK_KIND_I32) return -1;
            f->u.i32 = u->r.inext;
            got_i = 1;
        } else if (strcmp(name, "inextp") == 0) {
            if (f->kind != TR_CK_KIND_I32) return -1;
            f->u.i32 = u->r.inextp;
            got_p = 1;
        }
    }
    if (!got_seed || !got_i || !got_p) return -1;
    return 0;
}

int tr_tick_sim_load(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint)
{
    if (!sim || !checkpoint) return TR_TICK_ERR_ARG;
    if (!checkpoint->has_rng) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "checkpoint has no random state");
    }
    sim->ck = checkpoint;
    sim->npcs = checkpoint->npcs;
    sim->players = checkpoint->players;
    sim->projectiles = checkpoint->projectiles;
    sim->items = checkpoint->items;
    sim->gen_rand_seed = checkpoint->gen_rand_seed;
    sim->last_seed = checkpoint->last_seed;
    sim->err[0] = 0;

    tr_rng_stream_init(&sim->main_rand, TR_RNG_STREAM_MAIN);
    tr_rng_stream_init(&sim->gen_rand, TR_RNG_STREAM_GEN);
    sim->main_rand.u = checkpoint->main_rand;
    sim->gen_rand.u = checkpoint->gen_rand;
    tr_rng_stream_set_verify(&sim->main_rand, sim->main_draws, TR_TICK_DRAW_CAP);
    tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_draws, TR_TICK_DRAW_CAP);
    tr_rng_stream_set_blocks(&sim->main_rand, sim->main_blocks, 8, TR_TICK_BLOCK_CALLS);
    tr_rng_stream_set_blocks(&sim->gen_rand, sim->gen_blocks, 8, TR_TICK_BLOCK_CALLS);
    return TR_TICK_OK;
}

int tr_tick_sim_store(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint)
{
    tr_ck_field_t *mr;
    tr_ck_field_t *gr;
    if (!sim || !checkpoint) return TR_TICK_ERR_ARG;
    if (sim->ck != checkpoint) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "store checkpoint is not the loaded checkpoint");
    }
    checkpoint->main_rand = sim->main_rand.u;
    checkpoint->gen_rand = sim->gen_rand.u;
    checkpoint->gen_rand_seed = sim->gen_rand_seed;
    checkpoint->last_seed = sim->last_seed;
    mr = find_field_mut(&checkpoint->bin_section[5], "Main._rand");
    gr = find_field_mut(&checkpoint->bin_section[5], "WorldGen._genRand");
    if (!mr || !gr) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "random objects missing on store");
    }
    if (store_urand(&mr->value, &sim->main_rand.u) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot write Main._rand");
    }
    if (store_urand(&gr->value, &sim->gen_rand.u) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot write WorldGen._genRand");
    }
    return TR_TICK_OK;
}

int tr_tick_sim_get_bool(tr_tick_sim_t *sim, int section, const char *name, int *out)
{
    tr_ck_value_t *v = tr_tick_sim_field_value(sim, section, name);
    if (!v || !out) return -1;
    if (v->kind != TR_CK_KIND_BOOL) return -1;
    *out = v->b ? 1 : 0;
    return 0;
}

int tr_tick_sim_set_bool(tr_tick_sim_t *sim, int section, const char *name, int v)
{
    tr_ck_value_t *val = tr_tick_sim_field_value(sim, section, name);
    if (!val) return -1;
    if (val->kind != TR_CK_KIND_BOOL) return -1;
    val->b = v ? 1 : 0;
    return 0;
}

int tr_tick_sim_get_i32(tr_tick_sim_t *sim, int section, const char *name, int32_t *out)
{
    tr_ck_value_t *v = tr_tick_sim_field_value(sim, section, name);
    if (!v || !out) return -1;
    if (v->kind != TR_CK_KIND_I32) return -1;
    *out = v->u.i32;
    return 0;
}

int tr_tick_sim_set_i32(tr_tick_sim_t *sim, int section, const char *name, int32_t v)
{
    tr_ck_value_t *val = tr_tick_sim_field_value(sim, section, name);
    if (!val) return -1;
    if (val->kind != TR_CK_KIND_I32) return -1;
    val->u.i32 = v;
    return 0;
}

int tr_tick_sim_get_f32(tr_tick_sim_t *sim, int section, const char *name, float *out)
{
    tr_ck_value_t *v = tr_tick_sim_field_value(sim, section, name);
    if (!v || !out) return -1;
    if (v->kind != TR_CK_KIND_F32) return -1;
    *out = v->u.f32;
    return 0;
}

int tr_tick_sim_set_f32(tr_tick_sim_t *sim, int section, const char *name, float v)
{
    tr_ck_value_t *val = tr_tick_sim_field_value(sim, section, name);
    if (!val) return -1;
    if (val->kind != TR_CK_KIND_F32) return -1;
    val->u.f32 = v;
    return 0;
}

int tr_tick_sim_get_f64(tr_tick_sim_t *sim, int section, const char *name, double *out)
{
    tr_ck_value_t *v = tr_tick_sim_field_value(sim, section, name);
    if (!v || !out) return -1;
    if (v->kind != TR_CK_KIND_F64) return -1;
    *out = v->u.f64;
    return 0;
}

int tr_tick_sim_set_f64(tr_tick_sim_t *sim, int section, const char *name, double v)
{
    tr_ck_value_t *val = tr_tick_sim_field_value(sim, section, name);
    if (!val) return -1;
    if (val->kind != TR_CK_KIND_F64) return -1;
    val->u.f64 = v;
    return 0;
}

int tr_tick_sim_get_number(tr_tick_sim_t *sim, int section, const char *name, double *out)
{
    tr_ck_value_t *v = tr_tick_sim_field_value(sim, section, name);
    if (!v || !out) return -1;
    if (v->kind == TR_CK_KIND_F64) {
        *out = v->u.f64;
        return 0;
    }
    if (v->kind == TR_CK_KIND_F32) {
        *out = (double)v->u.f32;
        return 0;
    }
    if (v->kind == TR_CK_KIND_I32) {
        *out = (double)v->u.i32;
        return 0;
    }
    if (v->kind == TR_CK_KIND_I64) {
        *out = (double)v->u.i64;
        return 0;
    }
    return -1;
}

int tr_tick_sim_set_number(tr_tick_sim_t *sim, int section, const char *name, double v)
{
    tr_ck_value_t *val = tr_tick_sim_field_value(sim, section, name);
    if (!val) return -1;
    if (val->kind == TR_CK_KIND_F64) {
        val->u.f64 = v;
        return 0;
    }
    if (val->kind == TR_CK_KIND_F32) {
        val->u.f32 = (float)v;
        return 0;
    }
    if (val->kind == TR_CK_KIND_I32) {
        val->u.i32 = (int32_t)v;
        return 0;
    }
    if (val->kind == TR_CK_KIND_I64) {
        val->u.i64 = (int64_t)v;
        return 0;
    }
    return -1;
}

int tr_tick_sim_nested_get_i32(tr_tick_sim_t *sim, int section, const char *obj,
                               const char *field, int32_t *out)
{
    tr_ck_value_t *o = tr_tick_sim_field_value(sim, section, obj);
    tr_ck_value_t *f;
    if (!o || !out) return -1;
    f = tr_tick_sim_obj_field(o, field);
    if (!f || f->kind != TR_CK_KIND_I32) return -1;
    *out = f->u.i32;
    return 0;
}

int tr_tick_sim_nested_set_i32(tr_tick_sim_t *sim, int section, const char *obj,
                               const char *field, int32_t v)
{
    tr_ck_value_t *o = tr_tick_sim_field_value(sim, section, obj);
    tr_ck_value_t *f;
    if (!o) return -1;
    f = tr_tick_sim_obj_field(o, field);
    if (!f || f->kind != TR_CK_KIND_I32) return -1;
    f->u.i32 = v;
    return 0;
}

int tr_tick_sim_nested_get_bool(tr_tick_sim_t *sim, int section, const char *obj,
                                const char *field, int *out)
{
    tr_ck_value_t *o = tr_tick_sim_field_value(sim, section, obj);
    tr_ck_value_t *f;
    if (!o || !out) return -1;
    f = tr_tick_sim_obj_field(o, field);
    if (!f || f->kind != TR_CK_KIND_BOOL) return -1;
    *out = f->b ? 1 : 0;
    return 0;
}

int tr_tick_sim_nested_get_f64(tr_tick_sim_t *sim, int section, const char *obj,
                               const char *field, double *out)
{
    tr_ck_value_t *o = tr_tick_sim_field_value(sim, section, obj);
    tr_ck_value_t *f;
    if (!o || !out) return -1;
    f = tr_tick_sim_obj_field(o, field);
    if (!f || f->kind != TR_CK_KIND_F64) return -1;
    *out = f->u.f64;
    return 0;
}
