/* Exact port of the inline aiStyle 77 body (Moon Lord core).
 * Oracle: NPC.cs 26674-27028. Census type 398. Unknown types fail closed.
 * Fixtures reach the localAI[3] intro, the ai[1]==60 NewNPC of types 397/396,
 * the ai[0]==0 hover, the vulnerable phase, despawn and the ai[0]==2 death
 * drama (fk-ml-defeat). SoundEngine.PlaySound is culled under Main.dedServ after
 * argument evaluation. MoonlordDeathDrama.RequestLight writes captured
 * _lightSources and requestedLight. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/unified_random.h"
#include "terraria/world.h"
#include "terraria/tile_query.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <string.h>

static const int32_t k_style77_types[] = {
    398
};

int tr_npc_style77_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style77_types) / sizeof(k_style77_types[0]); i++) {
        if (k_style77_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_077 NPC.cs %d", (int)line);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center.X. Entity.cs 77. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float *x, float *y)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / vec2_len(*x, *y);
    *x *= val;
    *y *= val;
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += move_speed;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += move_speed;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= move_speed;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= move_speed;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += move_speed;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += move_speed;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= move_speed;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= move_speed;
    }
}

static void vec2_lerp(float *x, float *y, float x2, float y2, float amount)
{
    /* FNA Vector2.Lerp. Vector2.cs 274-277. */
    *x = *x + (x2 - *x) * amount;
    *y = *y + (y2 - *y) * amount;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

/* The three MoonlordDeathDrama lists, looked up every tick: where each was
 * last found in the statics section (index + 1, per sim in pool 52; a
 * device function-local static would not persist), checked by one compare
 * before the scan. */
enum { TR_PF_POOL_DRAMA_AT = 52, DRAMA_AT_PIECES = 0, DRAMA_AT_EXPLOSIONS = 1, DRAMA_AT_LIGHTS = 2 };

static tr_ck_value_t *ck_named_at(tr_tick_sim_t *sim, const char *name, int slot)
{
    tr_ck_section_t *sec = &sim->ck->bin_section[0];
    int32_t *at = (int32_t *)tr_tick_sim_pool(sim, TR_PF_POOL_DRAMA_AT, 4 * sizeof(int32_t));
    int32_t i;
    if (at) {
        i = at[slot] - 1;
        if (i >= 0 && i < sec->field_count && sec->fields[i].name
            && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0) {
            if (at)
                at[slot] = i + 1;
            return &sec->fields[i].value;
        }
    }
    return NULL;
}

/* MoonlordDeathDrama._explosions and _pieces: five-field objects in the
 * schema layout order. tr_moonlord_death_drama_update advances and removes
 * them (critters lane). */
enum { DRAMA_CAP = 4096, DRAMA_FIELDS = 5 };
static const char *const k_explosion_names[DRAMA_FIELDS] = { "_frame", "_frameCounter",
                                                             "_frameSpeed", "_origin",
                                                             "_position" };
static const char *const k_piece_names[DRAMA_FIELDS] = { "_origin", "_position", "_rotation",
                                                         "_rotationVelocity", "_velocity" };
static const char k_explosion_type[] = "Terraria.GameContent.Events.MoonlordDeathDrama+MoonlordExplosion";
static const char k_piece_type[] = "Terraria.GameContent.Events.MoonlordDeathDrama+MoonlordPiece";

/* Per-sim pool 31 (tr_tick_sim_pool; npc-combat id table in npc_shell.c):
 * backing storage for the _explosions / _pieces / _lightSources lists. */
typedef struct {
    tr_ck_value_t ex_items[DRAMA_CAP];
    tr_ck_value_t ex_fields[DRAMA_CAP][DRAMA_FIELDS];
    tr_ck_value_t pc_items[DRAMA_CAP];
    tr_ck_value_t pc_fields[DRAMA_CAP][DRAMA_FIELDS];
    tr_ck_value_t light[8192];
    /* drama_list_append's repack scratch (per sim, so threads stepping
     * different sims never share it). */
    tr_ck_value_t tmp[DRAMA_CAP][DRAMA_FIELDS];
} drama_pool_t;

static drama_pool_t *drama_pool(tr_tick_sim_t *sim)
{
    return tr_tick_sim_pool(sim, 31, sizeof(drama_pool_t));
}

static int drama_list_append(tr_tick_sim_t *sim, const char *name, tr_ck_value_t *items,
                             tr_ck_value_t (*fields)[DRAMA_FIELDS], const char *type_name,
                             const char *const *names, const tr_ck_value_t *vals)
{
    tr_ck_value_t *list = ck_named(&sim->ck->bin_section[0], name);
    int32_t n, k;
    if (!items || !fields)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "drama pool for %s", name);
    if (!list)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing %s NPC.cs 26846", name);
    if (list->kind == TR_CK_KIND_NULL) {
        list->kind = TR_CK_KIND_LIST;
        list->n = 0;
        list->u.seq.items = NULL;
        list->u.seq.type_name = NULL;
        list->u.seq.type_len = 0;
        list->u.seq.rank = 0;
        list->u.seq.lengths = NULL;
    }
    if (list->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s kind NPC.cs 26846", name);
    n = (int32_t)list->n;
    if (n + 1 > DRAMA_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented %s past %d entries NPC.cs 26846", name, DRAMA_CAP);
    /* Repack every entry into rows 0..n-1: removals in
     * tr_moonlord_death_drama_update shift items but not their field rows. */
    {
        /* Per-call scratch: fully rewritten before the copy back. */
        drama_pool_t *dp = drama_pool(sim);
        tr_ck_value_t (*tmp)[DRAMA_FIELDS];
        if (!dp)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "drama pool for %s", name);
        tmp = dp->tmp;
        for (k = 0; k < n; k++) {
            const tr_ck_value_t *o = &list->u.seq.items[k];
            if (o->kind != TR_CK_KIND_OBJECT || o->n != DRAMA_FIELDS)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s entry shape", name);
            memcpy(tmp[k], o->u.object.fields, sizeof(tmp[k]));
        }
        for (k = 0; k < n; k++) {
            if (list->u.seq.items != items)
                items[k] = list->u.seq.items[k];
            memcpy(fields[k], tmp[k], sizeof(fields[k]));
            items[k].u.object.fields = fields[k];
        }
    }
    memset(&items[n], 0, sizeof(items[n]));
    memcpy(fields[n], vals, sizeof(fields[n]));
    items[n].kind = TR_CK_KIND_OBJECT;
    items[n].n = DRAMA_FIELDS;
    items[n].u.object.type_name = type_name;
    items[n].u.object.type_len = (int32_t)strlen(type_name);
    items[n].u.object.names = (const char **)names;
    items[n].u.object.fields = fields[n];
    list->n = n + 1;
    list->u.seq.items = items;
    if (strstr(name, "_explosions"))
        sim->world.moonlord_death_drama_explosions = n + 1;
    else
        sim->world.moonlord_death_drama_pieces = n + 1;
    return TR_TICK_OK;
}

static void ck_vec2(tr_ck_value_t *v, float x, float y)
{
    v->kind = TR_CK_KIND_VEC2;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
}

static void ck_f32(tr_ck_value_t *v, float f)
{
    v->kind = TR_CK_KIND_F32;
    v->u.f32 = f;
}


static tr_ck_value_t *obj_field(tr_ck_value_t *o, const char *name)
{
    int32_t k;
    for (k = 0; k < o->n; k++)
        if (o->u.object.names[k] && strcmp(o->u.object.names[k], name) == 0)
            return &o->u.object.fields[k];
    return NULL;
}

static int drama_list(tr_tick_sim_t *sim, const char *name, int slot, tr_ck_value_t **out)
{
    tr_ck_value_t *list = ck_named_at(sim, name, slot);
    *out = NULL;
    if (!list)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing %s Main.cs 14750", name);
    if (list->kind == TR_CK_KIND_NULL)
        return TR_TICK_OK;
    if (list->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s kind Main.cs 14750", name);
    *out = list;
    return TR_TICK_OK;
}

int tr_moonlord_death_drama_update(tr_tick_sim_t *sim)
{
    /* MoonlordDeathDrama.Update. MoonlordDeathDrama.cs 123-162, piece and
     * explosion Update/Dead 20-44, 84-106 (critters lane, strip 0104). */
    float max_x = (float)(sim->world.max_tiles_x * 16), max_y = (float)(sim->world.max_tiles_y * 16);
    tr_ck_value_t *list;
    int32_t i, n;
    int rc, flag = 0;

    rc = drama_list(sim, "Terraria.GameContent.Events.MoonlordDeathDrama._pieces", DRAMA_AT_PIECES, &list);
    if (rc != TR_TICK_OK)
        return rc;
    for (i = 0, n = list ? list->n : 0; i < n; i++) {
        tr_ck_value_t *o = &list->u.seq.items[i];
        tr_ck_value_t *pos = o->kind == TR_CK_KIND_OBJECT ? obj_field(o, "_position") : NULL;
        tr_ck_value_t *vel = o->kind == TR_CK_KIND_OBJECT ? obj_field(o, "_velocity") : NULL;
        tr_ck_value_t *rot = o->kind == TR_CK_KIND_OBJECT ? obj_field(o, "_rotation") : NULL;
        tr_ck_value_t *rv = o->kind == TR_CK_KIND_OBJECT ? obj_field(o, "_rotationVelocity") : NULL;
        int dead;
        if (!pos || !vel || !rot || !rv || pos->kind != TR_CK_KIND_VEC2
            || vel->kind != TR_CK_KIND_VEC2 || rot->kind != TR_CK_KIND_F32
            || rv->kind != TR_CK_KIND_F32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "MoonlordPiece shape");
        vel->u.vec2.y += 0.3f;
        rot->u.f32 += rv->u.f32;
        rv->u.f32 *= 0.99f;
        pos->u.vec2.x += vel->u.vec2.x;
        pos->u.vec2.y += vel->u.vec2.y;
        if (!(pos->u.vec2.y > max_y - 480.0f) && !(pos->u.vec2.x < 480.0f))
            dead = pos->u.vec2.x >= max_x - 480.0f;
        else
            dead = 1;
        if (dead) {
            memmove(&list->u.seq.items[i], &list->u.seq.items[i + 1],
                    (size_t)(n - i - 1) * sizeof(list->u.seq.items[0]));
            n--;
            i--;
        }
    }
    if (list) {
        list->n = n;
        sim->world.moonlord_death_drama_pieces = n;
    }

    rc = drama_list(sim, "Terraria.GameContent.Events.MoonlordDeathDrama._explosions", DRAMA_AT_EXPLOSIONS, &list);
    if (rc != TR_TICK_OK)
        return rc;
    for (i = 0, n = list ? list->n : 0; i < n; i++) {
        tr_ck_value_t *o = &list->u.seq.items[i];
        tr_ck_value_t *pos = o->kind == TR_CK_KIND_OBJECT ? obj_field(o, "_position") : NULL;
        tr_ck_value_t *fc = o->kind == TR_CK_KIND_OBJECT ? obj_field(o, "_frameCounter") : NULL;
        tr_ck_value_t *fs = o->kind == TR_CK_KIND_OBJECT ? obj_field(o, "_frameSpeed") : NULL;
        tr_ck_value_t *fr = o->kind == TR_CK_KIND_OBJECT ? obj_field(o, "_frame") : NULL;
        int dead;
        if (!pos || !fc || !fs || !fr || pos->kind != TR_CK_KIND_VEC2 || fc->kind != TR_CK_KIND_I32
            || fs->kind != TR_CK_KIND_I32 || fr->kind != TR_CK_KIND_RECT || fs->u.i32 == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "MoonlordExplosion shape");
        fc->u.i32++;
        /* Texture.Frame(1, 7, 0, frameCounter / frameSpeed) on the 98 x 686
         * Explosion texture: no clamp. */
        fr->u.rect.x = 0;
        fr->u.rect.y = 98 * (fc->u.i32 / fs->u.i32);
        fr->u.rect.w = 98;
        fr->u.rect.h = 98;
        if (!(pos->u.vec2.y > max_y - 480.0f) && !(pos->u.vec2.x < 480.0f)
            && !(pos->u.vec2.x >= max_x - 480.0f))
            dead = fc->u.i32 >= fs->u.i32 * 7;
        else
            dead = 1;
        if (dead) {
            memmove(&list->u.seq.items[i], &list->u.seq.items[i + 1],
                    (size_t)(n - i - 1) * sizeof(list->u.seq.items[0]));
            n--;
            i--;
        }
    }
    if (list) {
        list->n = n;
        sim->world.moonlord_death_drama_explosions = n;
    }

    rc = drama_list(sim, "Terraria.GameContent.Events.MoonlordDeathDrama._lightSources", DRAMA_AT_LIGHTS, &list);
    if (rc != TR_TICK_OK)
        return rc;
    if (list) {
        int32_t mp = sim->world.my_player;
        const tr_tick_player_t *pl = player_at(sim, mp);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "MoonlordDeathDrama.Update myPlayer");
        for (i = 0; i < list->n; i++) {
            const tr_ck_value_t *v = &list->u.seq.items[i];
            float dx, dy;
            if (v->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "_lightSources entry");
            /* Entity.Distance: Vector2.Distance(Center, spot). */
            dx = pl->position.x + (float)(pl->width / 2) - v->u.vec2.x;
            dy = pl->position.y + (float)(pl->height / 2) - v->u.vec2.y;
            if ((float)sqrt((double)(dx * dx + dy * dy)) < 2000.0f) {
                flag = 1;
                break;
            }
        }
        list->n = 0;
    }
    sim->world.moonlord_death_drama_light_sources = 0;
    if (!flag)
        sim->world.moonlord_death_drama_requested_light = 0.0f;
    {
        float req = sim->world.moonlord_death_drama_requested_light;
        float *wh = &sim->world.moonlord_death_drama_whitening;
        if (req != *wh) {
            if (fabsf(req - *wh) < 0.02f)
                *wh = req;
            else
                *wh += (float)(req - *wh > 0.0f ? 1 : -1) * 0.02f;
        }
    }
    sim->world.moonlord_death_drama_requested_light = 0.0f;
    return TR_TICK_OK;
}

static int add_explosion(tr_tick_sim_t *sim, float x, float y)
{
    /* MoonlordDeathDrama.AddExplosion. MoonlordDeathDrama.cs 206-209, 92-99.
     * The Explosion texture is 98 x 686, framed 1 x 7 (patch 0102). */
    drama_pool_t *dp = drama_pool(sim);
    tr_ck_value_t *items = dp ? dp->ex_items : NULL;
    tr_ck_value_t (*fields)[DRAMA_FIELDS] = dp ? dp->ex_fields : NULL;
    tr_ck_value_t v[DRAMA_FIELDS];
    int32_t speed = tr_rng_next_range(&sim->main_rand, 2, 4, 208u);
    memset(v, 0, sizeof(v));
    v[0].kind = TR_CK_KIND_RECT;
    v[0].u.rect.x = 0;
    v[0].u.rect.y = 0;
    v[0].u.rect.w = 98;
    v[0].u.rect.h = 98;
    v[1].kind = TR_CK_KIND_I32;
    v[1].u.i32 = 0;
    v[2].kind = TR_CK_KIND_I32;
    v[2].u.i32 = speed;
    ck_vec2(&v[3], 49.0f, 49.0f);
    ck_vec2(&v[4], x, y);
    return drama_list_append(sim, "Terraria.GameContent.Events.MoonlordDeathDrama._explosions",
                             items, fields, k_explosion_type, k_explosion_names, v);
}

int tr_npc_moonlord_throw_pieces(tr_tick_sim_t *sim, float cx, float cy, int32_t seed)
{
    /* MoonlordDeathDrama.ThrowPieces. MoonlordDeathDrama.cs 189-199
     * (critters lane). Spine, Shoulder, Torso, Head. */
    drama_pool_t *dp = drama_pool(sim);
    tr_ck_value_t *items = dp ? dp->pc_items : NULL;
    tr_ck_value_t (*fields)[DRAMA_FIELDS] = dp ? dp->pc_fields : NULL;
    static const float origin[4][2] = { { 64.0f, 150.0f }, { 40.0f, 120.0f },
                                        { 192.0f, 252.0f }, { 138.0f, 185.0f } };
    static const float off[4][2] = { { 0.0f, 50.0f }, { 50.0f, -120.0f }, { 0.0f, 0.0f },
                                     { -0.0f, -200.0f } };
    static const float speed[4] = { 6.0f, 10.0f, 8.0f, 12.0f };
    const float pi = (float)3.141592653589793;
    tr_unified_random_t r;
    int k, rc;
    tr_urand_init(&r, seed);
    for (k = 0; k < 4; k++) {
        tr_ck_value_t v[DRAMA_FIELDS];
        float a = (float)tr_urand_next_double(&r) * (pi / 2.0f) - pi / 4.0f + pi;
        double rad = (double)a;
        float c = (float)cos(rad), sn = (float)sin(rad);
        float vx = 0.0f + (0.0f * c - 1.0f * sn), vy = 0.0f + (0.0f * sn + 1.0f * c);
        float px = k == 3 ? cx - 0.0f : cx + off[k][0];
        float py = k == 3 ? cy - 200.0f : cy + off[k][1];
        float av;
        memset(v, 0, sizeof(v));
        ck_vec2(&v[0], origin[k][0], origin[k][1]);
        ck_vec2(&v[1], px, py);
        ck_f32(&v[2], 0.0f);
        av = (float)tr_urand_next_double(&r) * 0.1f - 0.05f;
        ck_f32(&v[3], av);
        ck_vec2(&v[4], vx * speed[k], vy * speed[k]);
        rc = drama_list_append(sim, "Terraria.GameContent.Events.MoonlordDeathDrama._pieces",
                               items, fields, k_piece_type, k_piece_names, v);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int request_light(tr_tick_sim_t *sim, float light, float spot_x, float spot_y)
{
    /* MoonlordDeathDrama.RequestLight. MoonlordDeathDrama.cs 211-218. */
    /* tr_moonlord_death_drama_update clears _lightSources each frame. */
    enum { CAP = 8192 };
    drama_pool_t *dp = drama_pool(sim);
    tr_ck_value_t *extra = dp ? dp->light : NULL;
    tr_ck_value_t *list;
    int32_t n;

    list = ck_named(&sim->ck->bin_section[0],
                    "Terraria.GameContent.Events.MoonlordDeathDrama._lightSources");
    if (!list || !extra)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing MoonlordDeathDrama._lightSources NPC.cs 26712");
    if (list->kind == TR_CK_KIND_NULL) {
        list->kind = TR_CK_KIND_LIST;
        list->n = 0;
        list->u.seq.items = NULL;
        list->u.seq.type_name = NULL;
        list->u.seq.type_len = 0;
        list->u.seq.rank = 0;
        list->u.seq.lengths = NULL;
    }
    if (list->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "MoonlordDeathDrama._lightSources kind NPC.cs 26712");
    n = (int32_t)list->n;
    if (n + 1 > CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RequestLight list past %d NPC.cs 26712", CAP);
    if (n > 0 && list->u.seq.items != extra)
        memmove(extra, list->u.seq.items, (size_t)n * sizeof(extra[0]));
    memset(&extra[n], 0, sizeof(extra[0]));
    extra[n].kind = TR_CK_KIND_VEC2;
    extra[n].u.vec2.x = spot_x;
    extra[n].u.vec2.y = spot_y;
    list->n = n + 1;
    list->u.seq.items = extra;
    sim->world.moonlord_death_drama_light_sources = n + 1;
    if (light > 1.0f)
        light = 1.0f;
    if (sim->world.moonlord_death_drama_requested_light < light)
        sim->world.moonlord_death_drama_requested_light = light;
    return TR_TICK_OK;
}

static int spawn_head_and_hands(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 26717-26739. */
    int32_t array5[3];
    int32_t num1195 = 0;
    int32_t num1196;
    int32_t cx;
    int32_t cy;
    int32_t slot;
    int rc;
    tr_tick_npc_t *child;

    (void)tr_rng_next_max(&sim->main_rand, 3, 26718u);
    npc->ai[2] = 0.0f;
    npc->net_update = 1;
    cx = tr_f32_to_i32(entity_center_x(npc->position.x, npc->width));
    cy = tr_f32_to_i32(entity_center_y(npc->position.y, npc->height));
    for (num1196 = 0; num1196 < 2; num1196++) {
        rc = tr_npc_new(sim, cx + num1196 * 800 - 400, cy - 100, 397, npc->who_am_i,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= 200)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_077 hand NewNPC slot %d NPC.cs 26724", slot);
        child = npc_at(sim, slot);
        if (!child)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_077 hand NewNPC slot %d NPC.cs 26724", slot);
        child->ai[2] = (float)num1196;
        child->net_update = 1;
        array5[num1195++] = slot;
    }
    rc = tr_npc_new(sim, cx, cy - 400, 396, npc->who_am_i,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= 200)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_077 head NewNPC slot %d NPC.cs 26730", slot);
    child = npc_at(sim, slot);
    if (!child)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_077 head NewNPC slot %d NPC.cs 26730", slot);
    child->net_update = 1;
    array5[num1195++] = slot;
    for (num1196 = 0; num1196 < 3; num1196++) {
        child = npc_at(sim, array5[num1196]);
        if (!child)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_077 part slot %d NPC.cs 26734", array5[num1196]);
        child->ai[3] = (float)npc->who_am_i;
    }
    for (num1196 = 0; num1196 < 3; num1196++)
        npc->local_ai[num1196] = (float)array5[num1196];
    return TR_TICK_OK;
}

static int hover_toward_player(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t line)
{
    tr_tick_player_t *pl;
    float vx;
    float vy;
    float old_x;
    float old_y;
    int rc;

    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_077 missing target NPC.cs %d", (int)line);
    vx = entity_center_x(pl->position.x, pl->width)
        - entity_center_x(npc->position.x, npc->width);
    vy = entity_center_y(pl->position.y, pl->height)
        - entity_center_y(npc->position.y, npc->height) + 130.0f;
    if (vec2_len(vx, vy) > 20.0f) {
        vx -= npc->velocity.x;
        vy -= npc->velocity.y;
        vec2_normalize(&vx, &vy);
        vx *= 8.0f;
        vy *= 8.0f;
        old_x = npc->velocity.x;
        old_y = npc->velocity.y;
        simple_fly_movement(npc, vx, vy, 0.5f);
        vec2_lerp(&npc->velocity.x, &npc->velocity.y, old_x, old_y, 0.5f);
    }
    return TR_TICK_OK;
}

static int parts_missing(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.cs 26756-26764. */
    int32_t i0;
    int32_t i1;
    int32_t i2;
    tr_tick_npc_t *a;
    tr_tick_npc_t *b;
    tr_tick_npc_t *c;

    if (npc->local_ai[0] < 0.0f || npc->local_ai[1] < 0.0f || npc->local_ai[2] < 0.0f)
        return 1;
    i0 = tr_f32_to_i32(npc->local_ai[0]);
    i1 = tr_f32_to_i32(npc->local_ai[1]);
    i2 = tr_f32_to_i32(npc->local_ai[2]);
    a = npc_at(sim, i0);
    b = npc_at(sim, i1);
    c = npc_at(sim, i2);
    if (!a || !a->active || a->type != 397)
        return 1;
    if (!b || !b->active || b->type != 397)
        return 1;
    if (!c || !c->active || c->type != 396)
        return 1;
    return 0;
}

static int all_parts_ai0_neg2(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.cs 26772-26780. */
    int32_t i0 = tr_f32_to_i32(npc->local_ai[0]);
    int32_t i1 = tr_f32_to_i32(npc->local_ai[1]);
    int32_t i2 = tr_f32_to_i32(npc->local_ai[2]);
    tr_tick_npc_t *a = npc_at(sim, i0);
    tr_tick_npc_t *b = npc_at(sim, i1);
    tr_tick_npc_t *c = npc_at(sim, i2);

    if (!a || a->ai[0] != -2.0f)
        return 0;
    if (!b || b->ai[0] != -2.0f)
        return 0;
    if (!c || c->ai[0] != -2.0f)
        return 0;
    return 1;
}

static int player_alive_flag(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.cs 26973-26987. */
    tr_tick_player_t *pl;
    int32_t i;
    int32_t n;

    if (npc->ai[0] == -2.0f || npc->ai[0] == -1.0f
        || npc->ai[0] == 2.0f || npc->ai[0] == 3.0f)
        return 1;
    pl = player_at(sim, npc->target);
    if (pl && pl->active && !pl->dead)
        return 1;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++) {
        pl = &sim->players[i];
        if (pl->active && !pl->dead)
            return 1;
    }
    return 0;
}

static float distance_to_target_center(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* Entity.Distance / Vector2.Distance. Entity.cs 247, Vector2.cs 155. */
    tr_tick_player_t *pl;
    float dx;
    float dy;

    pl = player_at(sim, npc->target);
    if (!pl)
        return 0.0f;
    dx = entity_center_x(npc->position.x, npc->width)
        - entity_center_x(pl->position.x, pl->width);
    dy = entity_center_y(npc->position.y, npc->height)
        - entity_center_y(pl->position.y, pl->height);
    return vec2_len(dx, dy);
}

static void random_unit_spread(tr_tick_sim_t *sim, float scale, uint32_t site, float *x, float *y)
{
    /* Utils.RandomVector2(Main.rand, -1, 1) (Utils.cs 1422), normalized
     * unless zero, then times 20 + NextFloat() * scale. */
    float m;
    *x = (float)tr_rng_next_double(&sim->main_rand, site) * 2.0f + -1.0f;
    *y = (float)tr_rng_next_double(&sim->main_rand, site) * 2.0f + -1.0f;
    if (*x != 0.0f || *y != 0.0f)
        vec2_normalize(x, y);
    m = 20.0f + (float)tr_rng_next_double(&sim->main_rand, site) * scale;
    *x *= m;
    *y *= m;
}

static int drama_spot_open(const tr_tick_sim_t *sim, float x, float y)
{
    /* Vector2.ToTileCoordinates, WorldGen.InWorld, !WorldGen.SolidTile. */
    const tr_world_t *w = &sim->ck->world;
    int32_t tx = (int32_t)(x / 16.0f), ty = (int32_t)(y / 16.0f);
    uint32_t b;
    uint16_t t;
    if (!tr_worldgen_in_world(tx, ty, 0, sim->world.max_tiles_x, sim->world.max_tiles_y))
        return 0;
    if (!w->tile_type || !w->state || tx >= w->width || ty >= w->height)
        return 1;
    b = w->state[tr_tile_id(w, tx, ty)].bits;
    t = w->tile_type[tr_tile_id(w, tx, ty)];
    /* WorldGen.SolidTile. WorldGen.cs 51917-51934. */
    if ((int32_t)t >= 699)
        return 1;
    return !((b & TR_STATE_ACTIVE) && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t]
             && !(b & TR_STATE_HALF_BLOCK) && !(b & TR_STATE_SLOPE_MASK)
             && !(b & TR_STATE_ACTUATED));
}

static int drama_dust(tr_tick_sim_t *sim, float x, float y, int32_t type, float ux, float uy,
                      float num1206, float lo, float span, uint32_t site, float fade_in,
                      float scale)
{
    /* NewDust first; the velocity's NextFloat runs after it. */
    int32_t ds = 6000;
    float m;
    int rc = tr_npc_dust_new(sim, x, y, 0, 0, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", x, y);
    m = (float)tr_rng_next_double(&sim->main_rand, site) * span + lo;
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", ux * num1206 * m, uy * num1206 * m);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade_in);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", scale);
    return rc;
}

static int core_death_drama(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float cx, float cy)
{
    /* The core's death drama. NPC.cs 26800-26916 (critters lane). Sounds,
     * the explosion sprites and NetMessage are presentation. */
    int32_t k;
    int rc;
    npc->dont_take_damage = 1;
    npc->velocity.x = npc->velocity.x + ((float)npc->direction - npc->velocity.x) * 0.98f;
    npc->velocity.y = npc->velocity.y + (-0.5f - npc->velocity.y) * 0.98f;
    npc->ai[1] += 1.0f;
    if (npc->ai[1] < 60.0f) {
        rc = request_light(sim, npc->ai[1] / 60.0f, cx, cy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[1] == 60.0f) {
        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            tr_tick_projectile_t *pr = &sim->projectiles[k];
            if (pr->active && (pr->type == 456 || pr->type == 462 || pr->type == 455
                               || pr->type == 452 || pr->type == 454)) {
                rc = tr_projectile_kill(sim, pr);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (k = 0; k < 200 && k < sim->npc_count; k++) {
            tr_tick_npc_t *o = &sim->npcs[k];
            if (o->active && o->type == 400) {
                rc = tr_npc_combat_hit_effect_dmg(sim, o, 0, 9999.0);
                if (rc != TR_TICK_OK)
                    return rc;
                o->active = 0;
            }
        }
    }
    if (fmodf(npc->ai[1], 3.0f) == 0.0f && npc->ai[1] < 580.0f && npc->ai[1] > 60.0f) {
        float vx, vy, px, py, num1203, num1204, num1205, num1206, num1207, fade_in, f;
        int flag75;
        int32_t num1208;
        random_unit_spread(sim, 400.0f, 26825u, &vx, &vy);
        px = cx + vx;
        py = cy + vy;
        flag75 = drama_spot_open(sim, px, py);
        num1203 = (float)tr_rng_next_range(&sim->main_rand, 6, 19, 26836u);
        num1204 = (float)3.141592653589793 * 2.0f / num1203;
        num1205 = (float)3.141592653589793 * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 26838u);
        num1206 = 1.0f + (float)tr_rng_next_double(&sim->main_rand, 26839u) * 2.0f;
        num1207 = 1.0f + (float)tr_rng_next_double(&sim->main_rand, 26840u);
        fade_in = 0.4f + (float)tr_rng_next_double(&sim->main_rand, 26841u);
        /* Utils.SelectRandom(Main.rand, 31, 229). */
        num1208 = tr_rng_next_max(&sim->main_rand, 2, 26842u) == 0 ? 31 : 229;
        if (flag75 && !sim->world.ded_serv) {
            rc = add_explosion(sim, px, py);
            if (rc != TR_TICK_OK)
                return rc;
            for (f = 0.0f; f < num1203 * 2.0f; f += 1.0f) {
                double r = (double)(num1205 + num1204 * f);
                float ux = 0.0f - 1.0f * (float)sin(r), uy = 0.0f + 1.0f * (float)cos(r);
                rc = drama_dust(sim, px, py, 229, ux, uy, num1206, 1.6f, 1.6f, 26849u, fade_in,
                                num1207);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (f = 0.0f; f < npc->ai[1] / 60.0f; f += 1.0f) {
            float qx, qy;
            random_unit_spread(sim, 800.0f, 26857u, &qx, &qy);
            qx += cx;
            qy += cy;
            if (drama_spot_open(sim, qx, qy)) {
                rc = drama_dust(sim, qx, qy, num1208, -0.0f, -1.0f, num1206, 1.6f, 0.9f, 26876u,
                                fade_in, num1207);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (fmodf(npc->ai[1], 15.0f) == 0.0f && npc->ai[1] < 480.0f && npc->ai[1] >= 90.0f
        && sim->world.net_mode != 1) {
        float vx, vy, px, py;
        random_unit_spread(sim, 400.0f, 26884u, &vx, &vy);
        px = cx + vx;
        py = cy + vy;
        if (drama_spot_open(sim, px, py)) {
            float dir = tr_rng_next_max(&sim->main_rand, 4, 26898u) < 2 ? 1.0f : -1.0f;
            float num1211 = dir * ((float)3.141592653589793 / 8.0f
                                   + (float)3.141592653589793 / 4.0f * (float)tr_rng_next_double(&sim->main_rand, 26898u));
            float ly = (0.0f - (float)tr_rng_next_double(&sim->main_rand, 26899u)) * 0.5f - 0.5f;
            double r = (double)num1211;
            float c = (float)cos(r), s = (float)sin(r);
            float ox = (0.0f * c - ly * s) * 6.0f, oy = (0.0f * s + ly * c) * 6.0f;
            int32_t slot = -1;
            rc = tr_projectile_new(sim, px, py, ox, oy, 622, 0, 0.0f, sim->world.my_player, 0.0f,
                                   0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->ai[1] >= 480.0f) {
        rc = request_light(sim, (npc->ai[1] - 480.0f) / 120.0f, cx, cy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[1] >= 600.0f) {
        npc->life = 0;
        rc = tr_npc_combat_hit_effect_dmg(sim, npc, 0, 1337.0);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_npc_check_dead(sim, npc);
    }
    return TR_TICK_OK;
}

static int core_despawn(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float cx, float cy, int *gone)
{
    /* Despawn when no player is left. NPC.cs 26918-26970 (critters lane).
     * NetMessage is presentation. */
    int32_t k;
    int rc;
    *gone = 0;
    npc->dont_take_damage = 1;
    /* Vector2.Lerp(velocity, (direction, -0.5), 0.98). */
    npc->velocity.x = npc->velocity.x + ((float)npc->direction - npc->velocity.x) * 0.98f;
    npc->velocity.y = npc->velocity.y + (-0.5f - npc->velocity.y) * 0.98f;
    npc->ai[1] += 1.0f;
    if (npc->ai[1] < 60.0f) {
        rc = request_light(sim, npc->ai[1] / 40.0f, cx, cy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[1] == 40.0f) {
        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            tr_tick_projectile_t *pr = &sim->projectiles[k];
            if (pr->active && (pr->type == 456 || pr->type == 462 || pr->type == 455
                               || pr->type == 452 || pr->type == 454))
                pr->active = 0;
        }
        for (k = 0; k < 200 && k < sim->npc_count; k++)
            if (sim->npcs[k].active && sim->npcs[k].type == 400)
                sim->npcs[k].active = 0;
        for (k = 0; k < 600; k++) {
            /* Main.gore[k].active = 0 for types 619-622; read and written
             * in the typed sim->gores pool. */
            if (!sim->gores[k].active || sim->gores[k].type < 619
                || sim->gores[k].type > 622)
                continue;
            sim->gores[k].active = 0;
        }
    }
    if (npc->ai[1] >= 60.0f) {
        for (k = 0; k < 200 && k < sim->npc_count; k++) {
            int32_t t = sim->npcs[k].type;
            if (sim->npcs[k].active && (t == 400 || t == 397 || t == 396))
                sim->npcs[k].active = 0;
        }
        npc->active = 0;
        sim->world.npc_lunar_apocalypse_is_up = 0;
        *gone = 1;
    }
    return TR_TICK_OK;
}

static void core_teleport(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Too far from the target: snap the body to it. NPC.cs 26995-27027. */
    const tr_tick_player_t *pl = player_at(sim, npc->target);
    float dx, dy;
    int32_t k, idx[3];
    npc->ai[0] = -2.0f;
    npc->net_update = 1;
    dx = entity_center_x(pl->position.x, pl->width) - 0.0f * 150.0f
        - entity_center_x(npc->position.x, npc->width);
    dy = entity_center_y(pl->position.y, pl->height) - 1.0f * 150.0f
        - entity_center_y(npc->position.y, npc->height);
    npc->position.x += dx;
    npc->position.y += dy;
    idx[0] = tr_f32_to_i32(npc->local_ai[0]);
    idx[1] = tr_f32_to_i32(npc->local_ai[1]);
    idx[2] = tr_f32_to_i32(npc->local_ai[2]);
    for (k = 0; k < 3; k++) {
        tr_tick_npc_t *o = npc_at(sim, idx[k]);
        if (o && o->active) {
            o->position.x += dx;
            o->position.y += dy;
            o->net_update = 1;
        }
    }
    for (k = 0; k < 200 && k < sim->npc_count; k++) {
        tr_tick_npc_t *o = &sim->npcs[k];
        if (o->active && o->type == 400) {
            o->position.x += dx;
            o->position.y += dy;
            o->net_update = 1;
        }
    }
}

int tr_npc_ai_style_077(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    float cx;
    float cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_077 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_077 has no checkpoint");
    if (!tr_npc_style77_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=77 NPC.cs 26674",
                                (int)npc->type);

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);

    /* NPC.cs 26676-26677. Next(93,100) is an argument, so it draws even
     * though PlaySound returns under dedServ. SoundEngine.cs 85-87. */
    if (npc->ai[0] != -1.0f && npc->ai[0] != 2.0f
        && tr_rng_next_max(&sim->main_rand, 200, 26676u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 93, 100, 26677u);

    /* NPC.cs 26679-26683. */
    if (npc->local_ai[3] == 0.0f) {
        npc->net_update = 1;
        npc->local_ai[3] = 1.0f;
        npc->ai[0] = -1.0f;
    }

    if (npc->ai[0] == -2.0f) {
        /* Re-summon after a teleport. NPC.cs 26685-26703 (critters lane). */
        npc->dont_take_damage = 1;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] < 60.0f) {
            rc = request_light(sim, npc->ai[1] / 30.0f, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] == 60.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 0.0f;
            if (sim->world.net_mode != 1 && npc->type == 398) {
                npc->ai[2] = (float)tr_rng_next_max(&sim->main_rand, 3, 26698u);
                npc->ai[2] = 0.0f;
                npc->net_update = 1;
            }
        }
    }

    if (npc->ai[0] == -1.0f) {
        npc->dont_take_damage = 1;
        npc->ai[1] += 1.0f;
        /* PlaySound 29 style 92. NPC.cs 26708-26709. No extra RNG. */
        if (npc->ai[1] < 60.0f) {
            rc = request_light(sim, npc->ai[1] / 30.0f, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] == 60.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 0.0f;
            if (sim->world.net_mode != 1 && npc->type == 398) {
                rc = spawn_head_and_hands(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (npc->ai[0] == 0.0f) {
        npc->dont_take_damage = 1;
        rc = hover_toward_player(sim, npc, 26747);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.net_mode != 1) {
            if (parts_missing(sim, npc)) {
                /* NPC.cs 26766-26770. A negative index would throw in C#
                 * before the flag74 reads, so it stays fail-closed. */
                if (npc->local_ai[0] < 0.0f || npc->local_ai[1] < 0.0f
                    || npc->local_ai[2] < 0.0f)
                    return fail_line(sim, 26772);
                npc->life = 0;
                rc = tr_npc_combat_hit_effect(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->active = 0;
            }
            if (all_parts_ai0_neg2(sim, npc)) {
                /* NPC.cs 26781-26785 (critters lane). */
                npc->ai[0] = 1.0f;
                npc->dont_take_damage = 0;
                npc->net_update = 1;
            }
        }
    } else if (npc->ai[0] == 1.0f) {
        /* NPC.cs 26789-26798 (critters lane). */
        npc->dont_take_damage = 0;
        rc = hover_toward_player(sim, npc, 26791);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 2.0f) {
        return core_death_drama(sim, npc, cx, cy);
    } else if (npc->ai[0] == 3.0f) {
        int gone = 0;
        rc = core_despawn(sim, npc, cx, cy, &gone);
        if (rc != TR_TICK_OK || gone)
            return rc;
    }

    if (!player_alive_flag(sim, npc)) {
        /* NPC.cs 26989-26993 (critters lane). */
        npc->ai[0] = 3.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
    }

    /* NPC.cs 26995-27027 (critters lane). */
    if (npc->ai[0] >= 0.0f && npc->ai[0] < 2.0f && sim->world.net_mode != 1
        && distance_to_target_center(sim, npc) > 2400.0f)
        core_teleport(sim, npc);

    return TR_TICK_OK;
}

int tr_npc_find_frame_style77(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style77_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-77 type NPC.cs 54663");
    }
    /* VanillaFindFrame type 398. NPC.cs 54663-54687. */
    if (npc->ai[0] <= 0.0f) {
        npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (npc->frame.y == 0) {
        /* The core opens. NPC.cs 54669-54679 (critters lane). */
        static const float off[4][2] = { { -10.0f, -15.0f }, { 10.0f, -15.0f },
                                         { -10.0f, 15.0f }, { 10.0f, 15.0f } };
        int k, rc;
        for (k = 0; k < 4; k++) {
            int32_t gs = 600;
            rc = tr_npc_gore_new(sim, npc->position.x + off[k][0], npc->position.y + off[k][1],
                                 npc->velocity.x, npc->velocity.y, 619 + k, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 50; k++) {
            int32_t ds = 6000;
            npc->frame.y = num;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 209, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 30.0)
        npc->frame_counter = 6.0;
    npc->frame.y = num * (((int32_t)npc->frame_counter % 30) / 6);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
