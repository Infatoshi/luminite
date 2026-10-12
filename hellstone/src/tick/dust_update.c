/* Dust.UpdateDust. Dust.cs 406-2016. Off-screen NewDust never activates a
 * slot, so only dust spawned on screen reaches here. Type 43 (reads
 * customData arms on an unknown-kind slot fail closed. Lighting.AddLight
 * feeds the client frame's light map (light.c) where ported; ModDust and ChildSafety
 * (Disabled = true, ChildSafety.cs 22) are no-ops. */

#include "world_update_priv.h"

#include "terraria/tick_checkpoint.h"
#include "terraria/world/dust_update.h"
#include "terraria/collision_tile.h"
#include "terraria/tile_collision.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"
#include "terraria/light.h"

#include <math.h>

enum { TR_DUST_POOL = 6000 };

static tr_ck_value_t *obj_get(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

/* obj_get with the index remembered by the caller: a dust pool's objects share
 * one layout, so the first match is at the same index in each (checked by
 * the interned name pointer there). */
typedef struct {
    int32_t idx;
    const char *nm;
} obj_hint_t;

static tr_ck_value_t *obj_get_hint(tr_ck_value_t *obj, const char *name, obj_hint_t *h)
{
    tr_ck_value_t *f;
    if (obj && obj->kind == TR_CK_KIND_OBJECT && h->nm && h->idx < obj->n
        && obj->u.object.names[h->idx] == h->nm)
        return &obj->u.object.fields[h->idx];
    f = obj_get(obj, name);
    if (f) {
        h->idx = (int32_t)(f - obj->u.object.fields);
        h->nm = obj->u.object.names[h->idx];
    }
    return f;
}

static tr_ck_value_t *dust_pool(tr_tick_sim_t *sim)
{
    int s;
    if (!sim->ck)
        return NULL;
    for (s = 0; s < 2; s++) {
        tr_ck_section_t *sec = &sim->ck->bin_section[s == 0 ? TR_TICK_SEC_COLLECTIONS : 3];
        int32_t i;
        for (i = 0; i < sec->field_count; i++) {
            if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0)
                return &sec->fields[i].value;
        }
    }
    return NULL;
}

/* One field of a pool dust object, with the load/store kind check. A field
 * the object lacks is left out (*out = NULL); a present field of the wrong
 * kind is a state error, since a silent zero would hide a divergence. */
static int dust_field_get(tr_tick_sim_t *sim, int32_t i, tr_ck_value_t *d,
                          const char *name, int kind, tr_ck_value_t **out,
                          const char *what)
{
    tr_ck_value_t *f = obj_get(d, name);

    if (!f) {
        *out = NULL;
        return TR_TICK_OK;
    }
    if (f->kind != kind)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].%s %s", (int)i,
                                name, what);
    *out = f;
    return TR_TICK_OK;
}

/* One Main.dust slot, tree pool object -> sim->dust[i]. Load semantics: a
 * slot without a bool active (UpdateDust skips it, Dust.cs 416-424) stays
 * inactive with zero fields. */
static int dust_load_slot(tr_tick_sim_t *sim, int32_t i, tr_ck_value_t *d)
{
    tr_tick_dust_t *t = &sim->dust[i];
    tr_ck_value_t *f;
    int rc;

    memset(t, 0, sizeof(*t));
    if (d->kind != TR_CK_KIND_OBJECT)
        return TR_TICK_OK;
    f = obj_get(d, "active");
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return TR_TICK_OK;
    t->active = f->b ? 1 : 0;
#define DUST_FIELD(name, kind)                                                \
    do {                                                                      \
        rc = dust_field_get(sim, i, d, name, TR_CK_KIND_##kind, &f, "load");  \
        if (rc != TR_TICK_OK)                                                 \
            return rc;                                                        \
    } while (0)
    DUST_FIELD("type", I32);
    if (f) t->type = f->u.i32;
    DUST_FIELD("position", VEC2);
    if (f) { t->position_x = f->u.vec2.x; t->position_y = f->u.vec2.y; }
    DUST_FIELD("velocity", VEC2);
    if (f) { t->velocity_x = f->u.vec2.x; t->velocity_y = f->u.vec2.y; }
    DUST_FIELD("scale", F32);
    if (f) t->scale = f->u.f32;
    DUST_FIELD("rotation", F32);
    if (f) t->rotation = f->u.f32;
    DUST_FIELD("fadeIn", F32);
    if (f) t->fade_in = f->u.f32;
    DUST_FIELD("alpha", I32);
    if (f) t->alpha = f->u.i32;
    DUST_FIELD("noGravity", BOOL);
    if (f) t->no_gravity = f->b ? 1 : 0;
    DUST_FIELD("noLight", BOOL);
    if (f) t->no_light = f->b ? 1 : 0;
    DUST_FIELD("noLightEmittence", BOOL);
    if (f) t->no_light_emittence = f->b ? 1 : 0;
    DUST_FIELD("color", COLOR);
    if (f) {
        t->color_r = f->u.color.r;
        t->color_g = f->u.color.g;
        t->color_b = f->u.color.b;
        t->color_a = f->u.color.a;
    }
    DUST_FIELD("frame", RECT);
    if (f) {
        t->frame_x = f->u.rect.x;
        t->frame_y = f->u.rect.y;
        t->frame_w = f->u.rect.w;
        t->frame_h = f->u.rect.h;
    }
    DUST_FIELD("firstFrame", BOOL);
    if (f) t->first_frame = f->b ? 1 : 0;
    DUST_FIELD("dustIndex", I32);
    if (f) t->dust_index = f->u.i32;
#undef DUST_FIELD
    return TR_TICK_OK;
}

int tr_world_dust_typed_load(tr_tick_sim_t *sim)
{
    tr_ck_value_t *pool = dust_pool(sim);
    int32_t i, n;

    memset(sim->dust, 0, sizeof(sim->dust));
    if (!pool || pool->kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    n = pool->n < TR_TICK_DUST_N ? pool->n : TR_TICK_DUST_N;
    for (i = 0; i < n; i++) {
        int rc = dust_load_slot(sim, i, &pool->u.seq.items[i]);

        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Typed Main.dust: refresh one slot from the tree pool after a tick-time
 * writer touched it there (combat.c funnel). The tree pool is still the
 * live copy, so this keeps sim->dust[] current for the typed readers that
 * land later; it copies every field the object carries and zeroes a slot
 * the pool lacks, exactly like the load above. No pool (no checkpoint) is
 * a no-op. */
int tr_world_dust_typed_sync_slot(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *pool = dust_pool(sim);

    if (!pool || pool->kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    if (slot < 0 || slot >= pool->n || slot >= TR_TICK_DUST_N)
        return TR_TICK_OK;
    return dust_load_slot(sim, slot, &pool->u.seq.items[slot]);
}

/* Typed Main.dust (tick_sim.h): write sim->dust[] back into the tree's
 * collections pool where the sim is stored, before the collections repack
 * re-encodes it (tick_checkpoint.c). Only slots the load filled (a bool
 * active in the pool object) are written, so a defensive-skip slot keeps
 * its tree bytes; a present field of the wrong kind is a state error, as
 * at load. NOT yet wired: tr_tick_sim_store calls this only once every
 * tick-time dust reader and writer is typed, because until then the tree
 * pool is still the live copy and a write-back would clobber it (a tree
 * firstFrame=True written by NewDust this tick would revert to the
 * load-time snapshot). */
static int dust_store_field(tr_tick_sim_t *sim, int32_t i, tr_ck_value_t *d,
                            const char *name, int kind, tr_ck_value_t **out)
{
    tr_ck_value_t *f = obj_get(d, name);

    if (!f) {
        *out = NULL;
        return TR_TICK_OK;
    }
    if (f->kind != kind)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].%s store", (int)i,
                                name);
    *out = f;
    return TR_TICK_OK;
}

int tr_world_dust_typed_store(tr_tick_sim_t *sim)
{
    tr_ck_value_t *pool = dust_pool(sim);
    int32_t i, n;

    if (!pool || pool->kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    n = pool->n < TR_TICK_DUST_N ? pool->n : TR_TICK_DUST_N;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *d = &pool->u.seq.items[i];
        const tr_tick_dust_t *t = &sim->dust[i];
        tr_ck_value_t *f;
        int rc;

        if (d->kind != TR_CK_KIND_OBJECT)
            continue;
        f = obj_get(d, "active");
        if (!f || f->kind != TR_CK_KIND_BOOL)
            continue;
        f->b = t->active ? 1u : 0u;
        rc = dust_store_field(sim, i, d, "type", TR_CK_KIND_I32, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->u.i32 = t->type;
        rc = dust_store_field(sim, i, d, "position", TR_CK_KIND_VEC2, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) { f->u.vec2.x = t->position_x; f->u.vec2.y = t->position_y; }
        rc = dust_store_field(sim, i, d, "velocity", TR_CK_KIND_VEC2, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) { f->u.vec2.x = t->velocity_x; f->u.vec2.y = t->velocity_y; }
        rc = dust_store_field(sim, i, d, "scale", TR_CK_KIND_F32, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->u.f32 = t->scale;
        rc = dust_store_field(sim, i, d, "rotation", TR_CK_KIND_F32, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->u.f32 = t->rotation;
        rc = dust_store_field(sim, i, d, "fadeIn", TR_CK_KIND_F32, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->u.f32 = t->fade_in;
        rc = dust_store_field(sim, i, d, "alpha", TR_CK_KIND_I32, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->u.i32 = t->alpha;
        rc = dust_store_field(sim, i, d, "noGravity", TR_CK_KIND_BOOL, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->b = t->no_gravity ? 1u : 0u;
        rc = dust_store_field(sim, i, d, "noLight", TR_CK_KIND_BOOL, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->b = t->no_light ? 1u : 0u;
        rc = dust_store_field(sim, i, d, "noLightEmittence", TR_CK_KIND_BOOL, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->b = t->no_light_emittence ? 1u : 0u;
        rc = dust_store_field(sim, i, d, "color", TR_CK_KIND_COLOR, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) {
            f->u.color.r = t->color_r;
            f->u.color.g = t->color_g;
            f->u.color.b = t->color_b;
            f->u.color.a = t->color_a;
        }
        rc = dust_store_field(sim, i, d, "frame", TR_CK_KIND_RECT, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) {
            f->u.rect.x = t->frame_x;
            f->u.rect.y = t->frame_y;
            f->u.rect.w = t->frame_w;
            f->u.rect.h = t->frame_h;
        }
        rc = dust_store_field(sim, i, d, "firstFrame", TR_CK_KIND_BOOL, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->b = t->first_frame ? 1u : 0u;
        rc = dust_store_field(sim, i, d, "dustIndex", TR_CK_KIND_I32, &f);
        if (rc != TR_TICK_OK) return rc;
        if (f) f->u.i32 = t->dust_index;
    }
    return TR_TICK_OK;
}

/* Dust.customData is not in the state schema. Spawn sites that set it
 * record its kind here (TR_DUST_CUSTOM_*); a slot seen inactive is reset,
 * as NewDust only reuses inactive slots and nulls customData (Dust.cs 220).
 * Int 0/1 drive the 259/6/158/135 arm; other kinds fail closed in the arms
 * that read customData. */
_Static_assert(TR_TICK_DUST_CUSTOM_N == TR_DUST_POOL + 1, "dust customData size");

int tr_world_dust_custom_get(const tr_tick_sim_t *sim, int32_t slot)
{
    if (slot >= 0 && slot <= TR_DUST_POOL)
        return sim->dust_custom.kind[slot];
    return TR_DUST_CUSTOM_NULL;
}

void tr_world_dust_custom_set_npc(tr_tick_sim_t *sim, int32_t slot, int32_t npc_index)
{
    if (slot >= 0 && slot <= TR_DUST_POOL) {
        sim->dust_custom.kind[slot] = TR_DUST_CUSTOM_NPC;
        sim->dust_custom.npc[slot] = (int16_t)npc_index;
    }
}

void tr_world_dust_custom_set_proj(tr_tick_sim_t *sim, int32_t slot, int32_t proj_index)
{
    if (slot >= 0 && slot <= TR_DUST_POOL) {
        sim->dust_custom.kind[slot] = TR_DUST_CUSTOM_PROJ;
        sim->dust_custom.npc[slot] = (int16_t)proj_index;
    }
}

void tr_world_dust_custom_set_float(tr_tick_sim_t *sim, int32_t slot, float value)
{
    if (slot >= 0 && slot <= TR_DUST_POOL) {
        sim->dust_custom.kind[slot] = TR_DUST_CUSTOM_FLOAT;
        sim->dust_custom.f[slot] = value;
    }
}

void tr_world_dust_custom_set_vec2(tr_tick_sim_t *sim, int32_t slot, float x, float y)
{
    if (slot >= 0 && slot <= TR_DUST_POOL) {
        sim->dust_custom.kind[slot] = TR_DUST_CUSTOM_VEC2;
        sim->dust_custom.v[slot][0] = x;
        sim->dust_custom.v[slot][1] = y;
    }
}

void tr_world_dust_custom_set(tr_tick_sim_t *sim, int32_t slot, int kind)
{
    if (slot >= 0 && slot <= TR_DUST_POOL) {
        sim->dust_custom.kind[slot] = (uint8_t)kind;
        if (kind == TR_DUST_CUSTOM_PROJ)
            sim->dust_custom.npc[slot] = -1; /* projectile not named */
    }
}

void tr_world_dust_custom_set_player(tr_tick_sim_t *sim, int32_t slot, int32_t who)
{
    if (slot >= 0 && slot <= TR_DUST_POOL && who >= 0 && who < 256) {
        sim->dust_custom.kind[slot] = TR_DUST_CUSTOM_PLAYER;
        sim->dust_custom.player[slot] = (uint8_t)who;
    }
}

void tr_world_dust_custom_set_obj(tr_tick_sim_t *sim, const tr_ck_value_t *obj, int kind)
{
    tr_ck_value_t *pool = dust_pool(sim);
    if (!pool || pool->kind != TR_CK_KIND_ARRAY || !obj)
        return;
    if (obj >= pool->u.seq.items && obj < pool->u.seq.items + pool->n)
        tr_world_dust_custom_set(sim, (int32_t)(obj - pool->u.seq.items), kind);
}

/* WorldGen.SolidTile(Framing.GetTileSafely(position)). */
static int solid_at(const tr_tick_sim_t *sim, float px, float py)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t x = tr_f32_to_i32(px) >> 4;
    int32_t y = tr_f32_to_i32(py) >> 4;
    uint16_t t;
    if (!wu_in_array(w, x, y) || !wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    return wu_solid(sim, t) && !wu_solid_top(sim, t) && !wu_half(w, x, y)
        && wu_slope(w, x, y) == 0 && !wu_inactive(w, x, y);
}

static int solid_coll(tr_tick_sim_t *sim, float x, float y, int32_t wd, int32_t ht)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = x;
    pos.y = y;
    return tr_collision_solid_collision(&ctx, pos, wd, ht);
}

static int wet_coll(tr_tick_sim_t *sim, float x, float y, int32_t wd, int32_t ht)
{
    tr_vec2_t pos;
    pos.x = x;
    pos.y = y;
    return tr_tick_wet_collision(sim, pos, wd, ht);
}

static int32_t mr2(tr_tick_sim_t *sim, int32_t lo, int32_t hi, uint32_t site)
{
    return tr_rng_next_range(&sim->main_rand, lo, hi, site);
}

static int32_t mr(tr_tick_sim_t *sim, int32_t n, uint32_t site)
{
    return tr_rng_next_max(&sim->main_rand, n, site);
}

/* Sandstorm.ShouldSandstormDustPersist. Sandstorm.cs 127-133. */
static int sandstorm_dust_persist(const tr_tick_sim_t *sim)
{
    const tr_tick_player_t *p = &sim->players[sim->world.my_player];
    if (sim->world.sandstorm_happening && (p->zone3.value & (1u << 7))
        && (sim->world.bg_style == 2 || sim->world.bg_style == 5))
        return sim->world.bg_delay < 50;
    return 0;
}

#define DFAIL(line, what)                                                        \
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,                      \
                            "unimplemented Dust.UpdateDust type=%d %s Dust.cs %d", \
                            (int)type, what, (int)(line))
/* customData is a named Projectile: position += projectile.position -
 * projectile.oldPosition (only while active when ACT). An unnamed one
 * (index -1) fails closed. */
#define CUSTOM_PROJ_MOVE(line, act)                                              \
    do {                                                                         \
        int32_t pi_ = sim->dust_custom.npc[i];                                   \
        const tr_tick_projectile_t *pp_;                                         \
        if (pi_ < 0 || pi_ >= TR_TICK_SIM_PROJECTILE_CAP)                        \
            DFAIL(line, "customData projectile");                                \
        pp_ = &sim->projectiles[pi_];                                            \
        if (!(act) || pp_->active) {                                             \
            *PX += pp_->position.x - pp_->old_position.x;                        \
            *PY += pp_->position.y - pp_->old_position.y;                        \
        }                                                                        \
    } while (0)
#define CUSTOM(line)                                                             \
    do {                                                                         \
        if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_OTHER                             \
            || sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PLAYER                         \
            || sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PROJ                           \
            || sim->dust_custom.kind[i] == TR_DUST_CUSTOM_LENS)                          \
            DFAIL(line, "customData");                                           \
    } while (0)

/* The light of the torch-dust group (Dust.cs 832-959), as a function of the
 * dust's state at that point of UpdateDust (strip 0089 light map). */
#define DL_ADD(r, g, b) do { int rc_ = tr_light_add(sim, (int32_t)(px / 16.0f), (int32_t)(py / 16.0f), (r), (g), (b)); \
        if (rc_ != TR_TICK_OK) return rc_; } while (0)
#define DL_TORCH(t, a) do { int rc_ = tr_light_add_torch(sim, (int32_t)(px / 16.0f), (int32_t)(py / 16.0f), (t), (a)); \
        if (rc_ != TR_TICK_OK) return rc_; } while (0)
#define DL_UNIMP(line, what) return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, \
        "unimplemented Dust.UpdateDust type=%d %s Dust.cs %d", (int)type, what, (int)(line))
static int dust_torch_light(tr_tick_sim_t *sim, int32_t type, float px, float py, float sc,
                            int nl, int nle, int custom, float custom_f)
{
        if (!nl && !nle) {
            float num56 = sc * 1.4f;
            if (type == 29) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_ADD(num56 * 0.1f, num56 * 0.4f, num56);
            }
            else if (type == 75) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                /* Light only: outside the client frame there is no light map. */
                if (custom == TR_DUST_CUSTOM_OTHER && sim->client.on)
                    DL_UNIMP(851, "type 75 float customData light");
                if (custom == TR_DUST_CUSTOM_FLOAT) /* Dust.cs 844-845. */
                    DL_TORCH(8, num56 * custom_f);
                else
                    DL_TORCH(8, num56);
            }
            else if (type == 169) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(11, num56);
            }
            else if (type == 135) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(9, num56);
            }
            else if (type == 158) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(10, num56);
            }
            else if (type == 228) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_ADD(num56 * 0.7f, num56 * 0.65f, num56 * 0.3f);
            }
            else if (type == 229) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_ADD(num56 * 0.3f, num56 * 0.65f, num56 * 0.7f);
            }
            else if (type == 242) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(15, num56);
            }
            else if (type == 293) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                num56 *= 0.95f;
                DL_TORCH(16, num56);
            }
            else if (type == 294) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(17, num56);
            }
            else if (type >= 59 && type <= 65) {
                if (num56 > 0.8f)
                    num56 = 0.8f;

                DL_TORCH(1 + type - 59, num56);
            }
            else if (type == 127) {
                num56 *= 1.3f;
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_ADD(num56, num56 * 0.45f, num56 * 0.2f);
            }
            else if (type == 187) {
                num56 *= 1.3f;
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_ADD(num56 * 0.2f, num56 * 0.45f, num56);
            }
            else if (type == 295) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(18, num56);
            }
            else if (type == 296) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(19, num56);
            }
            else if (type == 297) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(20, num56);
            }
            else if (type == 298) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(21, num56);
            }
            else if (type == 307) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(22, num56);
            }
            else if (type == 310) {
                if (num56 > 1.0f)
                    num56 = 1.0f;

                DL_TORCH(23, num56);
            }
            else {
                if (num56 > 0.6f)
                    num56 = 0.6f;

                DL_ADD(num56, num56 * 0.65f, num56 * 0.4f);
            }
        }
    return TR_TICK_OK;
}

/* NewDust(position, w, h, type) then noGravity and scale, as the 159, 164,
 * 173 and 160/162 arms do. */
static int child_dust(tr_tick_sim_t *sim, float x, float y, int32_t wd, int32_t ht,
                      int32_t type, float scale)
{
    int32_t slot = 6000;
    int rc = tr_npc_dust_new(sim, x, y, wd, ht, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_set_bool(sim, slot, "noGravity", 1);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_dust_set_f32(sim, slot, "scale", scale);
}

int tr_world_update_dust(tr_tick_sim_t *sim)
{
    tr_ck_value_t *pool = dust_pool(sim);
    int32_t i, n, maxdraw;
    int sand_flag;
    obj_hint_t hint[12] = {{0, NULL}};

    if (sim->world.net_mode == 2 || !pool || pool->kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    /* Dust.cs 410-414. */
    sim->world.dust_lava_bubbles = 0;
    sim->world.snow_dust = 0;
    sim->world.dust_sand_storm_count = 0;
    sand_flag = sandstorm_dust_persist(sim);
    n = pool->n < TR_DUST_POOL ? pool->n : TR_DUST_POOL;
    maxdraw = sim->world.max_dust_to_draw;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *d = &pool->u.seq.items[i];
        tr_ck_value_t *act = obj_get_hint(d, "active", &hint[0]);
        tr_ck_value_t *tv, *pv, *vv, *sv, *rv, *fv, *ng, *nl, *nle, *av, *cv;
        int32_t type;
        float num113 = 0.1f;
        float *PX, *PY, *VX, *VY, *SC, *ROT, *FI;
        int32_t *AL;
        const tr_tick_player_t *me = &sim->players[sim->world.my_player];

        if (!act || act->kind != TR_CK_KIND_BOOL)
            continue;
        if (i >= maxdraw) {
            act->b = 0;
            continue;
        }
        if (!act->b) {
            sim->dust_custom.kind[i] = TR_DUST_CUSTOM_NULL;
            continue;
        }
        /* Dust.cs 421: the static Dust.dCount itself, which a NewDust from
         * this loop culls against (Dust.cs 161) and may reset (194). */
        sim->world.dust_d_count += 1.0f;
        tv = obj_get_hint(d, "type", &hint[1]);
        pv = obj_get_hint(d, "position", &hint[2]);
        vv = obj_get_hint(d, "velocity", &hint[3]);
        sv = obj_get_hint(d, "scale", &hint[4]);
        rv = obj_get_hint(d, "rotation", &hint[5]);
        fv = obj_get_hint(d, "fadeIn", &hint[6]);
        ng = obj_get_hint(d, "noGravity", &hint[7]);
        nl = obj_get_hint(d, "noLight", &hint[8]);
        nle = obj_get_hint(d, "noLightEmittence", &hint[9]);
        av = obj_get_hint(d, "alpha", &hint[10]);
        cv = obj_get_hint(d, "color", &hint[11]);
        if (!tv || !pv || !vv || !sv || !rv || !fv || !ng || !nl || !nle || !av || !cv
            || pv->kind != TR_CK_KIND_VEC2 || vv->kind != TR_CK_KIND_VEC2
            || sv->kind != TR_CK_KIND_F32 || rv->kind != TR_CK_KIND_F32
            || fv->kind != TR_CK_KIND_F32 || ng->kind != TR_CK_KIND_BOOL
            || nl->kind != TR_CK_KIND_BOOL || nle->kind != TR_CK_KIND_BOOL
            || av->kind != TR_CK_KIND_I32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] fields Dust.cs 416", (int)i);
        type = tv->u.i32;
        PX = &pv->u.vec2.x; PY = &pv->u.vec2.y;
        VX = &vv->u.vec2.x; VY = &vv->u.vec2.y;
        SC = &sv->u.f32; ROT = &rv->u.f32; FI = &fv->u.f32;
        AL = &av->u.i32;
#define NG (ng->b != 0)
#define NL (nl->b != 0)
#define NLE (nle->b != 0)
#define VMUL(f) do { *VX *= (f); *VY *= (f); } while (0)
/* Lighting.AddLight((int)(position.X / 16f), (int)(position.Y / 16f), r, g, b)
 * and its Vector2 overloads (Lighting.cs 135-150, 176). */
#define DLIGHT(r, g, b) do { int rcl_ = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), (r), (g), (b)); \
        if (rcl_ != TR_TICK_OK) return rcl_; } while (0)
#define DLIGHT_TORCH(t, a) do { int rcl_ = tr_light_add_torch(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), (t), (a)); \
        if (rcl_ != TR_TICK_OK) return rcl_; } while (0)
#define DCOLOR_OK (cv && cv->kind == TR_CK_KIND_COLOR)
        /* Dust.cs 426-431: ModDust none. 433: scale cap. 436-452:
         * ChildSafety.Disabled is true. */
        if (*SC > 10.0f)
            act->b = 0;
        if ((uint32_t)(type - 299) <= 2u || type == 305) {
            *SC *= 0.96f;
            *VY -= 0.01f;
        }
        if (type == 35)
            sim->world.dust_lava_bubbles++;
        *PX += *VX;
        *PY += *VY;
        if (type == 258) {
            ng->b = 1;
            *SC += 0.015f;
        }
        if (type == 309) {
            /* Dust.cs 470-476: lit in its own colour. */
            if (!DCOLOR_OK)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].color Dust.cs 471", (int)i);
            DLIGHT((float)cv->u.color.r / 255.0f * *SC, (float)cv->u.color.g / 255.0f * *SC,
                   (float)cv->u.color.b / 255.0f * *SC);
            *SC *= 0.97f;
        }
        if (((type >= 86 && type <= 92) || type == 286) && !NL && !NLE) {
            /* Dust.cs 478-520. */
            float num4 = *SC * 0.6f;
            float n6, n7, n8;
            if (num4 > 1.0f)
                num4 = 1.0f;
            n6 = n7 = n8 = num4;
            switch (type - 85) {
            case 3: n6 *= 0.0f; n7 *= 0.1f; n8 *= 1.3f; break;
            case 5: n6 *= 1.0f; n7 *= 0.1f; n8 *= 0.1f; break;
            case 4: n6 *= 0.0f; n7 *= 1.0f; n8 *= 0.1f; break;
            case 1: n6 *= 0.9f; n7 *= 0.0f; n8 *= 0.9f; break;
            case 6: n6 *= 1.3f; n7 *= 1.3f; n8 *= 1.3f; break;
            case 2: n6 *= 0.9f; n7 *= 0.9f; n8 *= 0.0f; break;
            default: break;
            }
            DLIGHT(num4 * n6, num4 * n7, num4 * n8);
        }
        if (((type >= 86 && type <= 92) || type == 286)
            && sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PROJ)
            CUSTOM_PROJ_MOVE(528, 1); /* Dust.cs 528-532 */
        else if (((type >= 86 && type <= 92) || type == 286)
            && sim->dust_custom.kind[i] != TR_DUST_CUSTOM_LENS)
            CUSTOM(524);
        if (type == 262 && !NL)
            DLIGHT(0.9f * *SC * 0.6f, 0.6f * *SC * 0.6f, 0.0f * *SC * 0.6f); /* Dust.cs 535-538 */
        if (type == 240 && sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PROJ)
            CUSTOM_PROJ_MOVE(540, 1); /* Dust.cs 540-544 */
        else if (type == 240)
            CUSTOM(540);
        if (type == 259 || type == 6 || type == 158 || type == 135) {
            CUSTOM(546);
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_INT1) {
                *SC *= 0.98f;
                *VY *= 0.98f;
            }
            if ((sim->dust_custom.kind[i] == TR_DUST_CUSTOM_INT0 || sim->dust_custom.kind[i] == TR_DUST_CUSTOM_INT1)
                && solid_coll(sim, *PX - 5.0f, *PY - 5.0f, 10, 10) && *FI == 0.0f) {
                *SC *= 0.9f;
                VMUL(0.25f);
            }
        }
        if (type == 263 || type == 264) {
            /* Dust.cs 563-575. Lighting is presentation. A Player customData
             * moves the dust with the player once, then clears. */
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PLAYER) {
                const tr_tick_player_t *cp = &sim->players[sim->dust_custom.player[i]];

                *PX += cp->position.x - cp->old_position.x;
                *PY += cp->position.y - cp->old_position.y;
                sim->dust_custom.kind[i] = TR_DUST_CUSTOM_NULL;
            } else if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PROJ) {
                CUSTOM_PROJ_MOVE(574, 0); /* Dust.cs 574-577: no active test */
            } else
                CUSTOM(569);
        }
        if (type == 230) {
            /* Dust.cs 580-597 (the drill beam sparks). */
            float num9 = *SC * 0.6f;
            int rcl;
            *SC += 0.02f;
            rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f),
                               num9 * (num9 * 0.5f), num9 * (num9 * 0.9f), num9 * (num9 * 1.0f));
            if (rcl != TR_TICK_OK)
                return rcl;
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PLAYER) {
                const tr_tick_player_t *cp = &sim->players[sim->dust_custom.player[i]];
                float cx = cp->position.x + (float)(cp->width / 2);
                float cy = cp->position.y + (float)(cp->height / 2);
                float vx = *PX - cx, vy = *PY - cy;
                float num13 = (float)sqrt((double)(vx * vx + vy * vy));
                float inv = 1.0f / num13;
                float k;
                vx *= inv;
                vy *= inv;
                *SC = fminf(*SC, num13 / 24.0f - 1.0f);
                k = 100.0f / fmaxf(50.0f, num13);
                *VX -= vx * k;
                *VY -= vy * k;
            } else {
                CUSTOM(590);
            }
        }
        if (type == 154 || type == 218) {
            *ROT += *VX * 0.3f;
            *SC -= 0.03f;
        }
        if (type == 172) {
            /* Dust.cs 607-617. */
            float n14 = *SC * 0.5f;
            if (n14 > 1.0f)
                n14 = 1.0f;
            DLIGHT(n14 * (n14 * 0.0f), n14 * (n14 * 0.25f), n14 * (n14 * 1.0f));
        }
        if (type == 182) {
            /* Dust.cs 619-638: spin, red light, then follow the player once
             * (customData = null). */
            *ROT += 1.0f;
            if (!NL) {
                float n18 = *SC * 0.25f;
                int rcl;
                if (n18 > 1.0f)
                    n18 = 1.0f;
                rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f),
                                   n18 * (n18 * 1.0f), n18 * (n18 * 0.2f), n18 * (n18 * 0.1f));
                if (rcl != TR_TICK_OK)
                    return rcl;
            }
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_OTHER)
                DFAIL(635, "customData");
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PLAYER) {
                const tr_tick_player_t *cp = &sim->players[sim->dust_custom.player[i]];
                *PX += cp->position.x - cp->old_position.x;
                *PY += cp->position.y - cp->old_position.y;
                sim->dust_custom.kind[i] = TR_DUST_CUSTOM_NULL;
            }
        }
        if (type == 261) {
            if (!NL && !NLE) {
                /* Dust.cs 642-649. */
                float n22 = *SC * 0.3f;
                if (n22 > 1.0f)
                    n22 = 1.0f;
                DLIGHT(0.4f * n22, 0.6f * n22, 0.7f * n22);
            }
            if (NG) {
                VMUL(0.93f);
                if (*FI == 0.0f)
                    *SC += 0.0025f;
            }
            *VX *= 0.97f;
            *VY *= 0.99f;
            *SC -= 0.0025f;
            CUSTOM(659);
        }
        if (type == 254 || type == 255) {
            /* Dust.cs 666-691. */
            float n23 = *SC * (type == 254 ? 0.35f : 0.25f);
            if (n23 > 1.0f)
                n23 = 1.0f;
            DLIGHT(n23 * (n23 * 0.9f), n23 * (n23 * 0.1f), n23 * (n23 * 0.75f));
        }
        if (type == 211 && NL && solid_coll(sim, *PX, *PY, 4, 4))
            act->b = 0;
        if (type == 284 && solid_coll(sim, *PX - 4.0f, *PY - 4.0f, 8, 8) && *FI == 0.0f)
            VMUL(0.25f);
        if (type == 213 || type == 260) {
            /* Dust.cs 699-718: rotation 0, light (255,217,48) or (255,48,48) / 255. */
            float n31 = *SC / 2.5f * 0.2f;
            float vx = 255.0f, vy = type == 213 ? 217.0f : 48.0f, vz = 48.0f;
            const float inv255 = 1.0f / 255.0f; /* FNA Vector3 / float multiplies by 1 / divider */
            *ROT = 0.0f;
            vx *= inv255; vy *= inv255; vz *= inv255;
            if (n31 > 1.0f)
                n31 = 1.0f;
            DLIGHT(vx * n31, vy * n31, vz * n31);
        }
        if (type == 157) {
            /* Dust.cs 720-729. */
            float n32 = *SC * 0.2f;
            DLIGHT(n32 * (n32 * 0.25f), n32 * (n32 * 1.0f), n32 * (n32 * 0.5f));
        }
        if (type == 206) {
            /* Dust.cs 731-741. */
            float n36;
            *SC -= 0.1f;
            n36 = *SC * 0.4f;
            DLIGHT(n36 * (n36 * 0.1f), n36 * (n36 * 0.6f), n36 * (n36 * 1.0f));
        }
        if (type == 163) {
            float n40 = *SC * 0.25f; /* Dust.cs 743-752 */
            DLIGHT(n40 * (n40 * 0.25f), n40 * (n40 * 1.0f), n40 * (n40 * 0.05f));
        }
        if (type == 205) {
            float n44 = *SC * 0.25f; /* Dust.cs 754-763 */
            DLIGHT(n44 * (n44 * 1.0f), n44 * (n44 * 0.05f), n44 * (n44 * 1.0f));
        }
        if (type == 170) {
            float n48 = *SC * 0.5f; /* Dust.cs 765-774 */
            DLIGHT(n48 * (n48 * 1.0f), n48 * (n48 * 1.0f), n48 * (n48 * 0.05f));
        }
        if (type == 156)
            DLIGHT_TORCH(12, *SC * 0.6f); /* Dust.cs 776-784 */
        if (type == 234)
            DLIGHT_TORCH(13, *SC * 0.6f); /* Dust.cs 786-790 */
        if (type == 175)
            *SC -= 0.05f;
        if (type == 174) {
            /* Dust.cs 795-802. */
            float n55;
            *SC -= 0.01f;
            n55 = *SC * 1.0f;
            if (n55 > 0.6f)
                n55 = 0.6f;
            DLIGHT(n55, n55 * 0.4f, 0.0f);
        }
        /* Main chain Dust.cs 810-1580. */
        if (type == 235) {
            (void)mr2(sim, -100, 101, 805u);
            (void)mr2(sim, -100, 101, 805u);
            *SC -= 0.01f;
        } else if (type == 228 || type == 279 || type == 229 || type == 6 || type == 242
                   || type == 135 || type == 127 || type == 187 || type == 75 || type == 169
                   || type == 29 || (type >= 59 && type <= 65) || type == 158 || type == 293
                   || type == 294 || type == 295 || type == 296 || type == 297 || type == 298
                   || type == 302 || type == 307 || type == 310) {
            if (!NG)
                *VY += 0.05f;
            if (type == 229 || type == 228 || type == 279) {
                /* A Projectile customData matches none of the NPC / Player /
                 * Vector2 arms (Dust.cs 815-832), so it is a no-op. */
                if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_OTHER)
                    DFAIL(815, "customData");
                if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PLAYER) {
                    /* Dust.cs 819-822: follow the player's step. */
                    const tr_tick_player_t *cp = &sim->players[sim->dust_custom.player[i]];
                    *PX += cp->position.x - cp->old_position.x;
                    *PY += cp->position.y - cp->old_position.y;
                } else if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_NPC) {
                    /* Dust.cs 815-818: follow the NPC's oldPos[1] step
                     * (critters lane, Moon Lord head). */
                    int32_t ni = sim->dust_custom.npc[i];
                    float ox, oy;
                    if (ni < 0 || ni >= TR_TICK_SIM_NPC_CAP
                        || tr_npc_old_pos_at(sim, ni, 1, &ox, &oy) != 0)
                        DFAIL(816, "customData NPC oldPos");
                    *PX += sim->npcs[ni].position.x - ox;
                    *PY += sim->npcs[ni].position.y - oy;
                } else if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_VEC2) {
                    /* Dust.cs 823-829 (critters lane). FNA Vector2 / float
                     * multiplies by 1 / divider. */
                    float dx = sim->dust_custom.v[i][0] - *PX, dy = sim->dust_custom.v[i][1] - *PY;
                    float len = (float)sqrt((double)(*VX * *VX + *VY * *VY));
                    if (dx != 0.0f || dy != 0.0f) {
                        float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
                        dx *= inv;
                        dy *= inv;
                    }
                    *VX = (*VX * 4.0f + dx * len) * (1.0f / 5.0f);
                    *VY = (*VY * 4.0f + dy * len) * (1.0f / 5.0f);
                }
            }
            {
                int rcl = dust_torch_light(sim, type, *PX, *PY, *SC, NL, NLE, sim->dust_custom.kind[i], sim->dust_custom.f[i]);
                if (rcl != TR_TICK_OK)
                    return rcl;
            }
        } else if (type == 306) {
            if (!NG)
                *VY += 0.05f;
            *SC -= 0.04f;
            if (solid_coll(sim, *PX - 5.0f, *PY - 5.0f, 10, 10) && *FI == 0.0f) {
                *SC *= 0.9f;
                VMUL(0.25f);
            }
        } else if (type == 269) {
            if (!NL) {
                /* Dust.cs 973-979. */
                float n57 = *SC * 1.4f;
                if (n57 > 1.0f)
                    n57 = 1.0f;
                DLIGHT(0.7f * n57, 0.65f * n57, 0.3f * n57);
            }
            CUSTOM(981);
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_VEC2) {
                /* Dust.cs 981-984. */
                float dx = sim->dust_custom.v[i][0] - *PX;

                *VX += 1.0f * (float)(dx > 0.0f ? 1 : dx < 0.0f ? -1 : 0) * *SC;
            }
        } else if (type == 159 || type == 164) {
            if (type == 159) {
                float n58 = *SC * 1.3f; /* Dust.cs 987-991 */
                if (n58 > 1.0f)
                    n58 = 1.0f;
                DLIGHT(n58, n58, n58 * 0.1f);
            } else {
                float n60 = *SC; /* Dust.cs 1015-1019 */
                if (n60 > 1.0f)
                    n60 = 1.0f;
                DLIGHT(n60, n60 * 0.1f, n60 * 0.8f);
            }
            if (NG) {
                if (*SC < 0.7f)
                    VMUL(1.075f);
                else if (mr(sim, 2, 997u) == 0)
                    VMUL(-0.95f);
                else
                    VMUL(1.05f);
                *SC -= 0.03f;
            } else {
                int rc;
                *SC += type == 159 ? 0.005f : -0.005f;
                VMUL(0.9f);
                *VX += (float)mr2(sim, -10, 11, 1005u) * 0.02f;
                *VY += (float)mr2(sim, -10, 11, 1006u) * 0.02f;
                if (mr(sim, 5, 1007u) == 0) {
                    rc = child_dust(sim, *PX, *PY, 4, 4, type, *SC * 2.5f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        } else if (type == 173) {
            {
                float n62 = *SC; /* Dust.cs 1043-1047 */
                if (n62 > 1.0f)
                    n62 = 1.0f;
                DLIGHT(n62 * 0.4f, n62 * 0.1f, n62);
            }
            if (NG) {
                VMUL(0.8f);
                *VX += (float)mr2(sim, -20, 21, 1048u) * 0.01f;
                *VY += (float)mr2(sim, -20, 21, 1049u) * 0.01f;
                *SC -= 0.01f;
            } else {
                *SC -= 0.015f;
                VMUL(0.8f);
                *VX += (float)mr2(sim, -10, 11, 1055u) * 0.005f;
                *VY += (float)mr2(sim, -10, 11, 1056u) * 0.005f;
                (void)mr(sim, 10, 1057u); /* == 10 never holds */
            }
        } else if (type == 304) {
            *VY = (float)sin((double)*ROT) / 5.0f;
            *ROT += 0.015f;
            if (*SC < 1.15f) {
                *AL = *AL - 20 > 0 ? *AL - 20 : 0;
                *SC += 0.0015f;
            } else {
                *AL += 6;
                if (*AL >= 255)
                    act->b = 0;
            }
            CUSTOM(1079);
        } else if (type == 184) {
            if (!NG) {
                VMUL(0.0f);
                *SC -= 0.01f;
            }
        } else if (type == 160 || type == 162) {
            {
                float n66 = *SC * 1.3f; /* Dust.cs 1099-1106 */
                if (n66 > 1.0f)
                    n66 = 1.0f;
                if (type == 162)
                    DLIGHT(n66, n66 * 0.7f, n66 * 0.1f);
                else
                    DLIGHT(n66 * 0.1f, n66, n66);
            }
            if (NG) {
                VMUL(0.8f);
                *VX += (float)mr2(sim, -20, 21, 1112u) * 0.04f;
                *VY += (float)mr2(sim, -20, 21, 1113u) * 0.04f;
                *SC -= 0.1f;
            } else {
                *SC -= 0.1f;
                *VX += (float)mr2(sim, -10, 11, 1118u) * 0.02f;
                *VY += (float)mr2(sim, -10, 11, 1119u) * 0.02f;
                if ((double)*SC > 0.3 && mr(sim, 50, 1120u) == 0) {
                    int rc = child_dust(sim, *PX - 4.0f, *PY - 4.0f, 1, 1, type, *SC * 1.5f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        } else if (type == 168) {
            {
                float n68 = *SC * 0.8f; /* Dust.cs 1126-1130 */
                if ((double)n68 > 0.55)
                    n68 = 0.55f;
                DLIGHT(n68, 0.0f, n68 * 0.8f);
            }
            *SC += 0.03f;
            *VX += (float)mr2(sim, -10, 11, 1133u) * 0.02f;
            *VY += (float)mr2(sim, -10, 11, 1134u) * 0.02f;
            VMUL(0.99f);
        } else if (type >= 139 && type < 143) {
            *VX *= 0.98f;
            *VY *= 0.98f;
            if (*VY < 1.0f)
                *VY += 0.05f;
            *SC += 0.009f;
            *ROT -= *VX * 0.4f;
            if (*VX > 0.0f)
                *ROT += 0.005f;
            else
                *ROT -= 0.005f;
        } else if (type == 14 || type == 16 || type == 31 || type == 46 || type == 124
                   || type == 186 || type == 188 || type == 303) {
            *VY *= 0.98f;
            *VX *= 0.98f;
            if (type == 31) {
                CUSTOM(1153);
                if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_FLOAT)
                    *VY += sim->dust_custom.f[i]; /* Dust.cs 1153-1156. */
                if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_NPC) {
                    /* Dust.cs 1158-1170 (critters lane). */
                    int32_t ni = sim->dust_custom.npc[i];
                    if (ni < 0 || ni >= TR_TICK_SIM_NPC_CAP)
                        DFAIL(1158, "customData NPC slot");
                    {
                        const tr_tick_npc_t *cn = &sim->npcs[ni];
                        float dx = cn->position.x - cn->old_position.x;
                        float dy = cn->position.y - cn->old_position.y;
                        *PX += dx;
                        *PY += dy;
                    }
                    if (NG)
                        VMUL(1.02f);
                    *AL -= 70;
                    if (*AL < 0)
                        *AL = 0;
                    *SC *= 0.97f;
                    if (*SC <= 0.01f) {
                        *SC = 0.0001f;
                        *AL = 255;
                    }
                } else if (NG) {
                    VMUL(1.02f);
                    *SC += 0.02f;
                    *AL += 4;
                    if (*AL > 255) {
                        *SC = 0.0001f;
                        *AL = 255;
                    }
                }
            }
            if (type == 303 && NG) {
                VMUL(1.02f);
                *SC += 0.03f;
                if (*AL < 90)
                    *AL = 90;
                *AL += 4;
                if (*AL > 255) {
                    *SC = 0.0001f;
                    *AL = 255;
                }
            }
        } else if (type == 32) {
            *SC -= 0.01f;
            *VX *= 0.96f;
            if (!NG)
                *VY += 0.1f;
        } else if (type >= 244 && type <= 247) {
            /* Dust.cs 1203-1260: coin glints light by the light map. */
            uint8_t lr, lg, lb, num70;
            float n71, n72, n73, n74 = 1.0f;
            *ROT += 0.1f * *SC;
            tr_light_get_color_rgb(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), &lr, &lg, &lb);
            num70 = (uint8_t)((lr + lg + lb) / 3);
            n71 = ((float)num70 / 270.0f + 1.0f) / 2.0f;
            n72 = ((float)num70 / 270.0f + 1.0f) / 2.0f;
            n73 = ((float)num70 / 270.0f + 1.0f) / 2.0f;
            n71 *= *SC * 0.9f;
            n72 *= *SC * 0.9f;
            n73 *= *SC * 0.9f;
            if (*AL < 255) {
                *SC += 0.09f;
                if (*SC >= 1.0f) {
                    *SC = 1.0f;
                    *AL = 255;
                }
            } else {
                if ((double)*SC < 0.8)
                    *SC -= 0.01f;
                if ((double)*SC < 0.5)
                    *SC -= 0.01f;
            }
            if (type == 244) { n71 *= 0.8862745f; n72 *= 0.4627451f; n73 *= 0.29803923f; n74 = 0.9f; }
            else if (type == 245) { n71 *= 0.5137255f; n72 *= 0.6745098f; n73 *= 0.6784314f; n74 = 1.0f; }
            else if (type == 246) { n71 *= 0.8f; n72 *= 0.70980394f; n73 *= 24.0f / 85.0f; n74 = 1.1f; }
            else if (type == 247) { n71 *= 0.6f; n72 *= 0.6745098f; n73 *= 37.0f / 51.0f; n74 = 1.2f; }
            n71 *= n74;
            n72 *= n74;
            n73 *= n74;
            if (!NLE) {
                int rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), n71, n72, n73);
                if (rcl != TR_TICK_OK)
                    return rcl;
            }
        } else if (type == 43) {
            /* Dust.cs 1261-1295: dims out by the light map. */
            uint8_t lr, lg, lb;
            float n75, n76, n77, n78, n79, n80;
            if (!cv || cv->kind != TR_CK_KIND_COLOR)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].color Dust.cs 1267", (int)i);
            *ROT += 0.1f * *SC;
            tr_light_get_color_rgb(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), &lr, &lg, &lb);
            n75 = (float)lr / 270.0f;
            n76 = (float)lg / 270.0f;
            n77 = (float)lb / 270.0f;
            n78 = (float)cv->u.color.r / 255.0f;
            n79 = (float)cv->u.color.g / 255.0f;
            n80 = (float)cv->u.color.b / 255.0f;
            n75 *= *SC * 1.07f * n78;
            n76 *= *SC * 1.07f * n79;
            n77 *= *SC * 1.07f * n80;
            if (*AL < 255) {
                *SC += 0.09f;
                if (*SC >= 1.0f) {
                    *SC = 1.0f;
                    *AL = 255;
                }
            } else {
                if ((double)*SC < 0.8)
                    *SC -= 0.01f;
                if ((double)*SC < 0.5)
                    *SC -= 0.01f;
            }
            if ((double)n75 < 0.05 && (double)n76 < 0.05 && (double)n77 < 0.05) {
                act->b = 0;
            } else if (!NLE) {
                int rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), n75, n76, n77);
                if (rcl != TR_TICK_OK)
                    return rcl;
            }
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_OTHER)
                DFAIL(1291, "customData Player");
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PLAYER) {
                /* Dust.cs 1288-1291: follow the player. */
                const tr_tick_player_t *cp = &sim->players[sim->dust_custom.player[i]];
                *PX += cp->position.x - cp->old_position.x;
                *PY += cp->position.y - cp->old_position.y;
            }
        } else if (type == 15 || type == 57 || type == 58 || type == 274 || type == 292) {
            *VY *= 0.98f;
            *VX *= 0.98f;
            if (!NLE) {
                /* Dust.cs 1301-1318. */
                float n81 = *SC;
                if (type != 15)
                    n81 = *SC * 0.8f;
                if (NL)
                    VMUL(0.95f);
                if (n81 > 1.0f)
                    n81 = 1.0f;
                if (type == 15)
                    DLIGHT(n81 * 0.45f, n81 * 0.55f, n81);
                else if (type == 57)
                    DLIGHT(n81 * 0.95f, n81 * 0.95f, n81 * 0.45f);
                else if (type == 58)
                    DLIGHT(n81, n81 * 0.55f, n81 * 0.75f);
            }
        } else if (type == 204) {
            if (*FI > *SC)
                *SC += 0.02f;
            else
                *SC -= 0.02f;
            VMUL(0.95f);
        } else if ((type >= 110 && type <= 114) || (type >= 311 && type <= 313)) {
            /* Dust.cs 1328-1383: light only. */
            float k = *SC * (type == 111 ? 0.125f : type == 313 ? 0.25f : 0.1f);
            if (k > 1.0f)
                k = 1.0f;
            switch (type) {
            case 110: DLIGHT(k * 0.2f, k, k * 0.5f); break;
            case 111: DLIGHT(k * 0.2f, k * 0.7f, k); break;
            case 112: DLIGHT(k * 0.8f, k * 0.2f, k * 0.8f); break;
            case 113: DLIGHT(k * 0.2f, k * 0.3f, k * 1.3f); break;
            case 114: DLIGHT(k * 1.2f, k * 0.5f, k * 0.4f); break;
            case 311: DLIGHT_TORCH(16, k); break;
            case 312: DLIGHT_TORCH(9, k); break;
            default: DLIGHT(k * 1.0f, k * 0.8f, k * 0.6f); break;
            }
        } else if (type == 66 || type == 267) {
            if (*VX < 0.0f)
                *ROT -= 1.0f;
            else
                *ROT += 1.0f;
            *VY *= 0.98f;
            *VX *= 0.98f;
            *SC += 0.02f;
            if (type == 267 && NL)
                nl->b = 0;
            {
                /* Dust.cs 1385-1420: lit in its own colour. */
                float k = *SC * 0.8f;
                if (k > 1.0f)
                    k = 1.0f;
                if (!DCOLOR_OK)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].color Dust.cs 1400", (int)i);
                if (type == 66 || (!NL && !NLE))
                    DLIGHT(k * ((float)cv->u.color.r / 255.0f), k * ((float)cv->u.color.g / 255.0f),
                           k * ((float)cv->u.color.b / 255.0f));
            }
        } else if (type == 20 || type == 21 || type == 231) {
            float n92;
            *SC += 0.005f;
            *VY *= 0.94f;
            *VX *= 0.94f;
            /* Dust.cs 1422-1440. */
            n92 = *SC * 0.8f;
            if (n92 > 1.0f)
                n92 = 1.0f;
            if (type == 21 && !NLE) {
                n92 = *SC * 0.4f;
                DLIGHT(n92 * 0.8f, n92 * 0.3f, n92);
            } else if (type == 231) {
                n92 = *SC * 0.4f;
                DLIGHT(n92, n92 * 0.5f, n92 * 0.3f);
            } else {
                DLIGHT(n92 * 0.3f, n92 * 0.6f, n92);
            }
        } else if (type == 27 || type == 45) {
            if (type == 27 && *FI >= 100.0f) {
                if ((double)*SC >= 1.5)
                    *SC -= 0.01f;
                else
                    *SC -= 0.05f;
                if ((double)*SC <= 0.5)
                    *SC -= 0.05f;
                if ((double)*SC <= 0.25)
                    *SC -= 0.05f;
            }
            VMUL(0.94f);
            *SC += 0.002f;
            float n93 = *SC; /* Dust.cs 1455-1473 */
            if (NL) {
                n93 *= 0.1f;
                *SC -= 0.06f;
                if (*SC < 1.0f)
                    *SC -= 0.06f;
                if (me->wet) {
                    *PX += me->velocity.x * 0.5f;
                    *PY += me->velocity.y * 0.5f;
                } else {
                    *PX += me->velocity.x;
                    *PY += me->velocity.y;
                }
            }
            if (n93 > 1.0f)
                n93 = 1.0f;
            DLIGHT(n93 * 0.6f, n93 * 0.2f, n93);
        } else if (type == 55 || type == 56 || type == 73 || type == 74) {
            VMUL(0.98f);
            if (!NLE) {
                /* Dust.cs 1477-1505. */
                float n94 = *SC * 0.8f;
                if (type == 55) {
                    if (n94 > 1.0f) n94 = 1.0f;
                    DLIGHT(n94, n94, n94 * 0.6f);
                } else if (type == 73) {
                    if (n94 > 1.0f) n94 = 1.0f;
                    DLIGHT(n94, n94 * 0.35f, n94 * 0.5f);
                } else if (type == 74) {
                    if (n94 > 1.0f) n94 = 1.0f;
                    DLIGHT(n94 * 0.35f, n94, n94 * 0.5f);
                } else {
                    n94 = *SC * 1.2f;
                    if (n94 > 1.0f) n94 = 1.0f;
                    DLIGHT(n94 * 0.35f, n94 * 0.5f, n94);
                }
            }
        } else if (type == 71 || type == 72) {
            float n95;
            VMUL(0.98f);
            n95 = *SC; /* Dust.cs 1507-1512 */
            if (n95 > 1.0f)
                n95 = 1.0f;
            DLIGHT(n95 * 0.2f, 0.0f, n95 * 0.1f);
        } else if (type == 76) {
            float y = me->velocity.y;
            sim->world.snow_dust++;
            *SC += 0.009f;
            if (y > 0.0f && *FI == 0.0f && *VY < y)
                *VY = *VY + (y - *VY) * 0.04f; /* MathHelper.Lerp */
            if (!NL && y > 0.0f)
                *PY += me->velocity.y * 0.2f;
            if (solid_coll(sim, *PX - 5.0f, *PY - 5.0f, 10, 10) && *FI == 0.0f) {
                *SC *= 0.9f;
                VMUL(0.25f);
            }
        } else if (type == 270) {
            VMUL(1.0050251f);
            *SC += 0.01f;
            *ROT = 0.0f;
            if (solid_coll(sim, *PX - 5.0f, *PY - 5.0f, 10, 10) && *FI == 0.0f) {
                *SC *= 0.95f;
                VMUL(0.25f);
            } else {
                *VY = (float)sin((double)(*PX * 0.0043982295f)) * 2.0f;
                *VY -= 3.0f;
                *VY /= 20.0f;
            }
        } else if (type == 271) {
            VMUL(1.0050251f);
            *SC += 0.003f;
            *ROT = 0.0f;
            *VY -= 4.0f;
            *VY /= 6.0f;
        } else if (type == 268) {
            float y2 = me->velocity.y;
            sim->world.dust_sand_storm_count++;
            VMUL(1.0050251f);
            *SC += 0.01f;
            if (!sand_flag)
                *SC -= 0.05f;
            *ROT = 0.0f;
            if (y2 > 0.0f && *FI == 0.0f && *VY < y2)
                *VY = *VY + (y2 - *VY) * 0.04f;
            if (!NL && y2 > 0.0f)
                *PY += y2 * 0.2f;
            if (solid_coll(sim, *PX - 5.0f, *PY - 5.0f, 10, 10) && *FI == 0.0f) {
                *SC *= 0.9f;
                VMUL(0.25f);
            } else {
                *VY = (float)sin((double)(*PX * 0.0043982295f)) * 2.0f;
                *VY += 3.0f;
            }
        } else if (!NG && type != 41 && type != 44 && type != 309) {
            if (type == 107)
                VMUL(0.9f);
            else
                *VY += 0.1f;
        }
        if (type == 5 || (type == 273 && NG))
            *SC -= 0.04f; /* Dust.cs 1581 */
        if (type == 308 || type == 33 || type == 52 || type == 266 || (type >= 98 && type <= 105)
            || type == 123 || type == 288) {
            if (*VX == 0.0f) {
                if (solid_coll(sim, *PX, *PY, 2, 2))
                    *SC = 0.0f;
                *ROT += 0.5f;
                *SC -= 0.01f;
            }
            if (wet_coll(sim, *PX, *PY, 4, 4)) {
                *AL += 20;
                *SC -= 0.1f;
            }
            *AL += 2;
            *SC -= 0.005f;
            if (*AL > 255)
                *SC = 0.0f;
            if (*VY > 4.0f)
                *VY = 4.0f;
            if (NG) {
                if (*VX < 0.0f)
                    *ROT -= 0.2f;
                else
                    *ROT += 0.2f;
                *SC += 0.03f;
                *VX *= 1.05f;
                *VY += 0.15f;
            }
        }
        if ((type == 35 || type == 152) && NG) {
            *SC += 0.03f;
            if (*SC < 1.0f)
                *VY += 0.075f;
            *VX *= 1.08f;
            if (*VX > 0.0f)
                *ROT += 0.01f;
            else
                *ROT -= 0.01f;
            if (type == 35) {
                /* Dust.cs 1629-1633. */
                float num96 = *SC * 0.6f;
                int rcl;
                if (num96 > 1.0f)
                    num96 = 1.0f;
                rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f + 1.0f),
                                   num96, num96 * 0.3f, num96 * 0.1f);
                if (rcl != TR_TICK_OK)
                    return rcl;
            }
        } else if (type == 67 || type == 92 || type == 185 || type == 107) {
            /* Dust.cs 1646-1673: light only. */
            float k = type == 107 ? *SC * 0.5f : *SC;
            int rcl = TR_TICK_OK;
            if (k > 1.0f)
                k = 1.0f;
            if (type != 107 && NL)
                k *= 0.1f;
            if (type == 67 || type == 92)
                rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), 0.0f, k * 0.8f, k);
            else if (type == 185)
                rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), k * 0.1f, k * 0.7f, k);
            else if (!NLE)
                rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), k * 0.1f, k, k * 0.4f);
            if (rcl != TR_TICK_OK)
                return rcl;
        } else if (type == 34 || type == 35 || type == 152) {
            if (!wet_coll(sim, *PX, *PY - 8.0f, 4, 4)) {
                *SC = 0.0f;
            } else {
                *AL += mr(sim, 2, 1682u);
                if (*AL > 255)
                    *SC = 0.0f;
                *VY = -0.5f;
                if (type == 34) {
                    *SC += 0.005f;
                } else {
                    (*AL)++;
                    *SC -= 0.01f;
                    *VY = -0.2f;
                }
                *VX += (float)mr2(sim, -10, 10, 1694u) * 0.002f;
                if ((double)*VX < -0.25)
                    *VX = -0.25f;
                if ((double)*VX > 0.25)
                    *VX = 0.25f;
            }
            if (type == 35) {
                float n100 = *SC * 0.3f + 0.4f; /* Dust.cs 1701-1707 */
                if (n100 > 1.0f)
                    n100 = 1.0f;
                DLIGHT(n100, n100 * 0.5f, n100 * 0.3f);
            }
        }
        if (type == 68) {
            float n101 = *SC * 0.3f; /* Dust.cs 1710-1716 */
            if (n101 > 1.0f)
                n101 = 1.0f;
            DLIGHT(n101 * 0.1f, n101 * 0.2f, n101);
        }
        if (type == 70) {
            float n102 = *SC * 0.3f; /* Dust.cs 1718-1724 */
            if (n102 > 1.0f)
                n102 = 1.0f;
            DLIGHT(n102 * 0.5f, 0.0f, n102);
        }
        if (type == 41) {
            *VX += (float)mr2(sim, -10, 11, 1722u) * 0.01f;
            *VY += (float)mr2(sim, -10, 11, 1723u) * 0.01f;
            if ((double)*VX > 0.75) *VX = 0.75f;
            if ((double)*VX < -0.75) *VX = -0.75f;
            if ((double)*VY > 0.75) *VY = 0.75f;
            if ((double)*VY < -0.75) *VY = -0.75f;
            *SC += 0.007f;
            {
                float n103 = *SC * 0.7f; /* Dust.cs 1741-1746 */
                if (n103 > 1.0f)
                    n103 = 1.0f;
                DLIGHT(n103 * 0.4f, n103 * 0.9f, n103);
            }
        } else if (type == 44) {
            *VX += (float)mr2(sim, -10, 11, 1742u) * 0.003f;
            *VY += (float)mr2(sim, -10, 11, 1743u) * 0.003f;
            if ((double)*VX > 0.35) *VX = 0.35f;
            if ((double)*VX < -0.35) *VX = -0.35f;
            if ((double)*VY > 0.35) *VY = 0.35f;
            if ((double)*VY < -0.35) *VY = -0.35f;
            *SC += 0.0085f;
        } else if (type != 304) {
            *VX *= 0.99f; /* Dust.cs 1770 */
        }
        if (type == 322 && !NG)
            *SC *= 0.98f;
        if (type != 79 && type != 268 && type != 304)
            *ROT += *VX * 0.5f; /* Dust.cs 1777 */
        if (*FI > 0.0f && *FI < 100.0f) {
            if (type == 235) {
                int32_t num105 = (int32_t)*FI - 1;
                *SC += 0.007f;
                if (num105 >= 0 && num105 <= 255) {
                    const tr_tick_player_t *pp;
                    float ux, uy, len, num106, inv, num107;
                    if (num105 >= sim->player_count || num105 >= TR_TICK_SIM_PLAYER_CAP)
                        DFAIL(1786, "fadeIn player out of range");
                    pp = &sim->players[num105];
                    ux = *PX - (pp->position.x + (float)(pp->width / 2));
                    uy = *PY - (pp->position.y + (float)(pp->height / 2));
                    len = (float)sqrt((double)(ux * ux + uy * uy));
                    num106 = 100.0f - len;
                    if (num106 > 0.0f)
                        *SC -= num106 * 0.0015f;
                    inv = 1.0f / (float)sqrt((double)(ux * ux + uy * uy));
                    ux *= inv;
                    uy *= inv;
                    num107 = (1.0f - *SC) * 20.0f;
                    ux *= 0.0f - num107;
                    uy *= 0.0f - num107;
                    /* (velocity * 4f + vector6) / 5f: FNA Vector2 / float
                     * multiplies by 1 / 5f (Dust.cs 1797). */
                    *VX = (*VX * 4.0f + ux) * (1.0f / 5.0f);
                    *VY = (*VY * 4.0f + uy) * (1.0f / 5.0f);
                }
            } else if (type == 46 || type == 213 || type == 260) {
                *SC += 0.1f;
            } else {
                *SC += 0.03f;
            }
            if (*SC > *FI)
                *FI = 0.0f;
        } else if (type != 304) {
            if (type == 213 || type == 260)
                *SC -= 0.2f;
            else
                *SC -= 0.01f;
        }
        /* Second chain Dust.cs 1817-1957. */
        if (type >= 130 && type <= 134) {
            /* Dust.cs 1818-1832: firework sparks light their tile (no noLight
             * test); 134 has no light. */
            float num108 = *SC > 1.0f ? 1.0f : *SC;
            float lr = 0.0f, lg = 0.0f, lb = 0.0f;
            int lit = 1;
            switch (type) {
            case 130: lr = num108 * 1.0f; lg = num108 * 0.5f; lb = num108 * 0.4f; break;
            case 131: lr = num108 * 0.4f; lg = num108 * 1.0f; lb = num108 * 0.6f; break;
            case 132: lr = num108 * 0.3f; lg = num108 * 0.5f; lb = num108 * 1.0f; break;
            case 133: lr = num108 * 0.9f; lg = num108 * 0.9f; lb = num108 * 0.3f; break;
            default: lit = 0; break;
            }
            if (lit) {
                int rcl = tr_light_add(sim, (int32_t)(*PX / 16.0f), (int32_t)(*PY / 16.0f), lr, lg, lb);
                if (rcl != TR_TICK_OK)
                    return rcl;
            }
            if (NG) {
                VMUL(0.93f);
                if (*FI == 0.0f)
                    *SC += 0.0025f;
            } else if (type == 131) {
                VMUL(0.98f);
                *VY -= 0.1f;
                *SC += 0.0025f;
            } else {
                VMUL(0.95f);
                *SC -= 0.0025f;
            }
        } else if (type == 278) {
            /* Dust.cs 1850-1855: glows in its own colour, scale capped at 1. */
            float num109 = *SC > 1.0f ? 1.0f : *SC;
            if (!NL && !NLE) {
                int rcl;
                if (!cv || cv->kind != TR_CK_KIND_COLOR)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].color Dust.cs 1855", (int)i);
                rcl = tr_light_add_pos(sim, *PX, *PY,
                                       (float)cv->u.color.r / 255.0f * num109,
                                       (float)cv->u.color.g / 255.0f * num109,
                                       (float)cv->u.color.b / 255.0f * num109);
                if (rcl != TR_TICK_OK)
                    return rcl;
            }
            if (NG) {
                VMUL(0.93f);
                if (*FI == 0.0f)
                    *SC += 0.0025f;
            } else {
                VMUL(0.95f);
                *SC -= 0.0025f;
            }
            if (solid_at(sim, *PX, *PY) && *FI == 0.0f && !NG) {
                *SC *= 0.9f;
                VMUL(0.25f);
            }
        } else if (type >= 219 && type <= 223) {
            {
                float n110 = *SC; /* Dust.cs 1873-1889 */
                if (n110 > 1.0f)
                    n110 = 1.0f;
                if (!NL) {
                    if (type == 219) DLIGHT(n110 * 1.0f, n110 * 0.5f, n110 * 0.4f);
                    if (type == 220) DLIGHT(n110 * 0.4f, n110 * 1.0f, n110 * 0.6f);
                    if (type == 221) DLIGHT(n110 * 0.3f, n110 * 0.5f, n110 * 1.0f);
                    if (type == 222) DLIGHT(n110 * 0.9f, n110 * 0.9f, n110 * 0.3f);
                }
            }
            if (NG) {
                VMUL(0.93f);
                if (*FI == 0.0f)
                    *SC += 0.0025f;
            }
            *VX *= 0.97f;
            *VY *= 0.99f;
            *SC -= 0.0025f;
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PLAYER) {
                /* Dust.cs 1899-1902: the dust rides its player. */
                const tr_tick_player_t *cp = &sim->players[sim->dust_custom.player[i]];
                *PX += cp->position.x - cp->old_position.x;
                *PY += cp->position.y - cp->old_position.y;
            } else {
                CUSTOM(1899);
            }
        } else if (type == 226 || type == 272) {
            if (type == 226) {
                float n111 = *SC; /* Dust.cs 1905-1910 */
                if (n111 > 1.0f)
                    n111 = 1.0f;
                if (!NL)
                    DLIGHT(n111 * 0.2f, n111 * 0.7f, n111 * 1.0f);
            } else {
                float n112 = *SC; /* Dust.cs 1926-1931 */
                if (n112 > 1.0f)
                    n112 = 1.0f;
                if (!NL)
                    DLIGHT(n112 * 0.5f, n112 * 0.2f, n112 * 0.8f);
            }
            if (NG) {
                VMUL(0.93f);
                if (*FI == 0.0f)
                    *SC += 0.0025f;
            }
            *VX *= 0.97f;
            *VY *= 0.99f;
            /* Dust.cs 1918: only a Player customData moves the dust. */
            if (sim->dust_custom.kind[i] == TR_DUST_CUSTOM_PLAYER) {
                const tr_tick_player_t *cp = &sim->players[sim->dust_custom.player[i]];
                *PX += cp->position.x - cp->old_position.x;
                *PY += cp->position.y - cp->old_position.y;
            } else if (sim->dust_custom.kind[i] != TR_DUST_CUSTOM_PROJ) {
                CUSTOM(1918);
            }
            *SC -= 0.01f;
        } else if (type != 304 && NG) {
            VMUL(0.92f);
            if (*FI == 0.0f)
                *SC -= 0.04f;
        }
#undef NG
#undef NL
#undef NLE
#undef VMUL
#undef DLIGHT
#undef DLIGHT_TORCH
#undef DCOLOR_OK
        if (*PY > sim->world.screen_position.y + (float)sim->world.screen_height)
            act->b = 0;
        /* dCount is a whole number inside the loop, so the 0.5-0.9 steps
         * never fire. Dust.cs 1962-1991. */
        if ((double)sim->world.dust_d_count == 0.5 || (double)sim->world.dust_d_count == 0.6
            || (double)sim->world.dust_d_count == 0.7 || (double)sim->world.dust_d_count == 0.8
            || (double)sim->world.dust_d_count == 0.9)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.UpdateDust dCount step Dust.cs 1962");
        if (*SC < num113)
            act->b = 0;
        if (!act->b)
            sim->dust_custom.kind[i] = TR_DUST_CUSTOM_NULL;
    }
    /* num is never counted, so dCount ends at 0. Dust.cs 2002-2014. */
    sim->world.dust_d_count = 0.0f;
    return TR_TICK_OK;
}

/* --- Main.DrawDust's writes (strip 0125, behind sim->draw_dust_kill) ------ */

typedef struct {
    int32_t r, g, b, a;
} dd_color_t;

static uint8_t dd_clamp(int32_t v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static dd_color_t dd_rgba(int32_t r, int32_t g, int32_t b, int32_t a)
{
    /* FNA Color(int, int, int, int) clamps each channel. */
    dd_color_t c;
    c.r = dd_clamp(r);
    c.g = dd_clamp(g);
    c.b = dd_clamp(b);
    c.a = dd_clamp(a);
    return c;
}

static int32_t dd_trunc(float v)
{
    return (int32_t)v;
}

static dd_color_t dd_mul(dd_color_t c, float s)
{
    /* FNA Color.Multiply: (int)(channel * scale), clamped. */
    return dd_rgba(dd_trunc((float)c.r * s), dd_trunc((float)c.g * s), dd_trunc((float)c.b * s),
                   dd_trunc((float)c.a * s));
}

static dd_color_t dd_lerp(dd_color_t a, dd_color_t b, float t)
{
    /* FNA Color.Lerp: (int)MathHelper.Lerp per channel. */
    return dd_rgba(dd_trunc((float)a.r + ((float)b.r - (float)a.r) * t),
                   dd_trunc((float)a.g + ((float)b.g - (float)a.g) * t),
                   dd_trunc((float)a.b + ((float)b.b - (float)a.b) * t),
                   dd_trunc((float)a.a + ((float)b.a - (float)a.a) * t));
}

static uint8_t dd_vec_byte(float v)
{
    /* FNA Color(Vector3/4): (byte)Clamp(v * 255, 0, 255). */
    float x = v * 255.0f;
    if (x < 0.0f)
        x = 0.0f;
    if (x > 255.0f)
        x = 255.0f;
    return (uint8_t)x;
}

/* Dust.GetAlpha (Dust.cs 2018-2263); ModDust is null. */
static dd_color_t dd_get_alpha(const tr_tick_sim_t *sim, int32_t type, int32_t alpha, int no_light,
                               int no_gravity, float scale, dd_color_t col, dd_color_t nc)
{
    static const dd_color_t white = { 255, 255, 255, 255 };
    float num = (float)(255 - alpha) / 255.0f;
    int32_t n6, n5, n4, n8;

    switch (type) {
    case 323: return white;
    case 308: case 309: return dd_rgba(225, 200, 250, 190);
    case 299: return dd_rgba(50, 255, 50, 200);
    case 300: return dd_rgba(50, 200, 255, 255);
    case 301: return dd_rgba(255, 50, 125, 200);
    case 305: return dd_rgba(200, 50, 200, 200);
    default: break;
    }
    if (type == 304) return dd_mul(white, num);
    if (type == 306) return dd_mul(col, num);
    if (type == 292) return white;
    if (type == 259) return dd_rgba(230, 230, 230, 230);
    if (type == 261) return dd_rgba(230, 230, 230, 115);
    if (type == 254 || type == 255) return dd_rgba(255, 255, 255, 0);
    if (type == 258) return dd_rgba(150, 50, 50, 0);
    if (type == 263 || type == 264)
        return dd_mul(dd_rgba(col.r / 2 + 127, col.g + 127, col.b + 127, col.a / 8), 0.5f);
    if (type == 235) return dd_rgba(255, 255, 255, 0);
    if (((type >= 86 && type <= 91) || type == 262 || type == 286) && !no_light)
        return dd_rgba(255, 255, 255, 0);
    if (type == 213 || type == 260) {
        int32_t n2 = dd_trunc(scale / 2.5f * 255.0f);
        return dd_rgba(n2, n2, n2, n2);
    }
    if (type == 64 && alpha == 255 && no_light) return dd_rgba(255, 255, 255, 0);
    if (type == 197) return dd_rgba(250, 250, 250, 150);
    if ((type >= 110 && type <= 114) || type == 311 || type == 312 || type == 313)
        return dd_rgba(200, 200, 200, 0);
    if (type == 204) return dd_rgba(255, 255, 255, 0);
    if (type == 181) return dd_rgba(200, 200, 200, 0);
    if (type == 182 || type == 206) return dd_rgba(255, 255, 255, 0);
    if (type == 159) return dd_rgba(250, 250, 250, 50);
    if (type == 163 || type == 205) return dd_rgba(250, 250, 250, 0);
    if (type == 170) return dd_rgba(200, 200, 200, 100);
    if (type == 180) return dd_rgba(200, 200, 200, 0);
    if (type == 175) return dd_rgba(200, 200, 200, 0);
    if (type == 183) return dd_rgba(50, 0, 0, 0);
    if (type == 172) return dd_rgba(250, 250, 250, 150);
    if (type == 160 || type == 162 || type == 164 || type == 173) {
        int32_t n3 = dd_trunc(250.0f * scale);
        return dd_rgba(n3, n3, n3, 0);
    }
    if (type == 92 || type == 106 || type == 107) return dd_rgba(255, 255, 255, 0);
    if (type == 185) return dd_rgba(200, 200, 255, 125);
    if (type == 127 || type == 187) return dd_rgba(nc.r, nc.g, nc.b, 25);
    if (type == 156 || type == 230 || type == 234) return dd_rgba(255, 255, 255, 0);
    if (type == 270) return dd_rgba(nc.r / 2 + 127, nc.g / 2 + 127, nc.b / 2 + 127, 25);
    if (type == 271) return dd_rgba(nc.r / 2 + 127, nc.g / 2 + 127, nc.b / 2 + 127, 127);
    if (type == 6 || type == 242 || type == 174 || type == 135 || type == 75 || type == 20
        || type == 21 || type == 231 || type == 169 || (type >= 130 && type <= 134)
        || type == 158 || (type >= 293 && type <= 298) || type == 307 || type == 310)
        return dd_rgba(nc.r, nc.g, nc.b, 25);
    if (type == 278) {
        dd_color_t r;
        r.r = dd_vec_byte(((float)nc.r / 255.0f) * ((float)col.r / 255.0f));
        r.g = dd_vec_byte(((float)nc.g / 255.0f) * ((float)col.g / 255.0f));
        r.b = dd_vec_byte(((float)nc.b / 255.0f) * ((float)col.b / 255.0f));
        r.a = 25;
        return r;
    }
    if (type >= 219 && type <= 223) {
        nc = dd_lerp(nc, white, 0.5f);
        return dd_rgba(nc.r, nc.g, nc.b, 25);
    }
    if (type == 226 || type == 272 || type == 228) {
        nc = dd_lerp(nc, white, 0.8f);
        return dd_rgba(nc.r, nc.g, nc.b, 25);
    }
    if (type == 279) {
        int32_t a = nc.a;
        nc = dd_lerp(nc, white, 0.8f);
        return dd_mul(dd_rgba(nc.r, nc.g, nc.b, a), scale < 1.0f ? scale : 1.0f);
    }
    if (type == 229 || type == 269) {
        nc = dd_lerp(nc, white, 0.6f);
        return dd_rgba(nc.r, nc.g, nc.b, 25);
    }
    if ((type == 68 || type == 70) && no_gravity) return dd_rgba(255, 255, 255, 0);
    if (type == 157) {
        float n7 = (float)(int32_t)sim->world.mouse_text_color / 100.0f - 1.6f;
        int32_t a2 = dd_trunc(100.0f * n7);
        n6 = dd_trunc(255.0f * n7) + 50;
        n5 = dd_trunc(255.0f * n7) + 50;
        n4 = dd_trunc(255.0f * n7) + 50;
        if (n6 > 255) n6 = 255;
        if (n5 > 255) n5 = 255;
        if (n4 > 255) n4 = 255;
        return dd_rgba(n6, n5, n4, a2);
    }
    if (type == 284) {
        dd_color_t r;
        r.r = dd_vec_byte(((float)nc.r / 255.0f) * ((float)col.r / 255.0f));
        r.g = dd_vec_byte(((float)nc.g / 255.0f) * ((float)col.g / 255.0f));
        r.b = dd_vec_byte(((float)nc.b / 255.0f) * ((float)col.b / 255.0f));
        r.a = col.a;
        return r;
    }
    if (type == 15 || type == 274 || type == 20 || type == 21 || type == 29 || type == 35
        || type == 41 || type == 44 || type == 27 || type == 45 || (type >= 55 && type <= 58)
        || type == 73 || type == 74) {
        num = (num + 3.0f) / 4.0f;
    } else if (type == 43) {
        num = (num + 9.0f) / 10.0f;
    } else {
        if (type >= 244 && type <= 247) return dd_rgba(255, 255, 255, 0);
        if (type == 66) return dd_rgba(nc.r, nc.g, nc.b, 0);
        if (type == 267) return dd_rgba(col.r, col.g, col.b, 0);
        if (type == 71) return dd_rgba(200, 200, 200, 0);
        if (type == 72) return dd_rgba(200, 200, 200, 200);
    }
    n6 = dd_trunc((float)nc.r * num);
    n5 = dd_trunc((float)nc.g * num);
    n4 = dd_trunc((float)nc.b * num);
    n8 = nc.a - alpha;
    if (n8 < 0) n8 = 0;
    if (n8 > 255) n8 = 255;
    return dd_rgba(n6, n5, n4, n8);
}

int tr_world_draw_dust_kill(tr_tick_sim_t *sim)
{
    /* Main.DrawDust (Main.cs 32484-32632): the second Rectangle assignment
     * wins, so every dust is culled against (screen - 1000, screen - 1050,
     * w + 2000, h + 2100); a dust outside it, or whose lit GetAlpha colour
     * is Color.Black, becomes inactive. The draws themselves are
     * presentation. */
    tr_ck_value_t *pool = dust_pool(sim);
    obj_hint_t hint[10] = { { 0, NULL } };
    int32_t i, n, rx, ry, rw, rh;

    if (!sim->draw_dust_kill || !pool || pool->kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    rx = (int32_t)sim->world.screen_position.x - 1000;
    ry = (int32_t)sim->world.screen_position.y - 1050;
    rw = sim->world.screen_width + 2000;
    rh = sim->world.screen_height + 2100;
    n = pool->n < sim->world.max_dust_to_draw ? pool->n : sim->world.max_dust_to_draw;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *d = &pool->u.seq.items[i];
        tr_ck_value_t *act = obj_get_hint(d, "active", &hint[0]);
        tr_ck_value_t *tv, *pv, *sv, *ng, *nl, *av, *cv;
        int32_t type, px, py;
        dd_color_t nc, col, res;

        if (!act || act->kind != TR_CK_KIND_BOOL || !act->b)
            continue;
        tv = obj_get_hint(d, "type", &hint[1]);
        pv = obj_get_hint(d, "position", &hint[2]);
        sv = obj_get_hint(d, "scale", &hint[3]);
        ng = obj_get_hint(d, "noGravity", &hint[4]);
        nl = obj_get_hint(d, "noLight", &hint[5]);
        av = obj_get_hint(d, "alpha", &hint[6]);
        cv = obj_get_hint(d, "color", &hint[7]);
        if (!tv || !pv || !sv || !ng || !nl || !av || !cv || tv->kind != TR_CK_KIND_I32
            || pv->kind != TR_CK_KIND_VEC2 || sv->kind != TR_CK_KIND_F32
            || ng->kind != TR_CK_KIND_BOOL || nl->kind != TR_CK_KIND_BOOL
            || av->kind != TR_CK_KIND_I32 || cv->kind != TR_CK_KIND_COLOR)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] fields Main.cs 32490",
                                    (int)i);
        type = tv->u.i32;
        px = (int32_t)pv->u.vec2.x;
        py = (int32_t)pv->u.vec2.y;
        if (!(px < rx + rw && rx < px + 4 && py < ry + rh && ry < py + 4)) {
            act->b = 0; /* Main.cs 32627-32629. */
            continue;
        }
        if (type == 6 || type == 15 || (type >= 59 && type <= 64)) {
            nc.r = nc.g = nc.b = nc.a = 255; /* Main.cs 32597-32598. */
        } else {
            uint8_t r, g, b;
            /* Lighting.GetColor((int)((double)X + 4.0) / 16, ...), Main.cs 32596. */
            tr_light_get_color_rgb(sim, (int32_t)((double)pv->u.vec2.x + 4.0) / 16,
                                   (int32_t)((double)pv->u.vec2.y + 4.0) / 16, &r, &g, &b);
            nc.r = r;
            nc.g = g;
            nc.b = b;
            nc.a = 255;
        }
        col.r = cv->u.color.r;
        col.g = cv->u.color.g;
        col.b = cv->u.color.b;
        col.a = cv->u.color.a;
        res = dd_get_alpha(sim, type, av->u.i32, nl->b != 0, ng->b != 0, sv->u.f32, col, nc);
        if (res.r == 0 && res.g == 0 && res.b == 0 && res.a == 255)
            act->b = 0; /* Main.cs 32620-32621. */
    }
    return TR_TICK_OK;
}
