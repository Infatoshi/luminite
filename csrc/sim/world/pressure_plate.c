/* Collision.SwitchTiles pressure-plate arm.
 * Oracle: Collision.cs:2250. Wiring.HitSwitch / TripWire live in wiring.c. */

#include "world_update_priv.h"

#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world/pressure_plate.h"
#include "terraria/world/wiring.h"

static int pp_unimp_col(tr_tick_sim_t *sim, int line, const char *fmt, ...)
{
    char buf[480];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Collision.cs:%d %s", line, buf);
}

static int float_intersect(float r1x, float r1y, float r1w, float r1h,
                           float r2x, float r2y, float r2w, float r2h)
{
    /* Utils.FloatIntersect. */
    return r1x < r2x + r2w && r1x + r1w > r2x && r1y < r2y + r2h
        && r1y + r1h > r2y;
}

int tr_world_switch_tiles(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                          int32_t width, int32_t height,
                          tr_tick_vec2_t old_pos, int32_t obj_type)
{
    /* Collision.SwitchTiles Collision.cs:2250. */
    const tr_world_t *w = wu_wc(sim);
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;
    int rc;

    num = tr_f32_to_i32(pos.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((pos.x + fw) / 16.0f) + 2;
    num3 = tr_f32_to_i32(pos.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((pos.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            int32_t type;
            int32_t plate;
            float vx;
            float vy;
            int flag;
            int32_t num5;
            int flag2;

            if (!wu_in_array(w, i, j))
                continue;
            type = (int32_t)wu_type(w, i, j);
            /* TileLoader.SwitchTiles: vanilla returns false. Collision.cs:2275. */
            plate = tr_tile_sets_pressure_plate(type);
            if (!wu_active(w, i, j)
                || ((plate == -1 || plate == -3) && type != 210 && type != 443))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16 + 12);
            flag = 0;
            if (plate == -4) {
                if (obj_type == 4) {
                    float r1x = 0.0f;
                    float r1y = 0.0f;
                    float r1w = 0.0f;
                    float r1h = 0.0f;
                    int32_t fx = wu_frame_x(w, i, j) / 22;

                    switch (fx) {
                    case 0:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16 + 16 - 10);
                        r1w = 16.0f;
                        r1h = 10.0f;
                        break;
                    case 1:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16);
                        r1w = 16.0f;
                        r1h = 10.0f;
                        break;
                    case 2:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16);
                        r1w = 10.0f;
                        r1h = 16.0f;
                        break;
                    case 3:
                        r1x = (float)(i * 16 + 16 - 10);
                        r1y = (float)(j * 16);
                        r1w = 10.0f;
                        r1h = 16.0f;
                        break;
                    default:
                        break;
                    }
                    if (float_intersect(r1x, r1y, r1w, r1h, pos.x, pos.y, fw, fh)
                        && !float_intersect(r1x, r1y, r1w, r1h,
                                            old_pos.x, old_pos.y, fw, fh)) {
                        rc = tr_wiring_hit_switch(sim, i, j);
                        if (rc != TR_TICK_OK)
                            return rc;
                        /* NetMessage.SendData 59: netMode 0 no-op. */
                        return TR_TICK_OK;
                    }
                }
                flag = 1;
            }
            if (flag || !(pos.x + fw > vx) || !(pos.x < vx + 16.0f)
                || !(pos.y + fh > vy)
                || !((double)pos.y < (double)vy + 4.01))
                continue;
            if (type == 210)
                return pp_unimp_col(sim, 2333, "WorldGen.ExplodeMine");
            if (old_pos.x + fw > vx && old_pos.x < vx + 16.0f
                && old_pos.y + fh > vy
                && (double)old_pos.y < (double)vy + 16.01)
                continue;
            if (type == 443) {
                if (obj_type == 1) {
                    rc = tr_wiring_hit_switch(sim, i, j);
                    if (rc != TR_TICK_OK)
                        return rc;
                    /* NetMessage.SendData 59: netMode 0 no-op. */
                }
                continue;
            }
            num5 = wu_frame_y(w, i, j) / 18;
            if (plate >= 0)
                num5 = plate;
            flag2 = 1;
            if ((num5 == 4 || num5 == 2 || num5 == 3 || num5 == 6
                 || num5 == 7)
                && obj_type != 1)
                flag2 = 0;
            if (num5 == 5 && (obj_type == 1 || obj_type == 4))
                flag2 = 0;
            if (!flag2)
                continue;
            rc = tr_wiring_hit_switch(sim, i, j);
            if (rc != TR_TICK_OK)
                return rc;
            /* NetMessage.SendData 59: netMode 0 no-op. Collision.cs:2361. */
            if (num5 == 7) {
                /* Collision.cs:2363 WorldGen.KillTile(i, j) with default
                 * fail/effectOnly/noItem; SendData 17 is netMode 1 only. */
                rc = tr_tick_kill_tile(sim, i, j);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

int tr_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player",
                                (int)slot);
    p = &sim->players[slot];
    if (!p->active)
        return TR_TICK_OK;
    /* Player.cs:23460. Isolated because phase player aborts in UpdateBiomes. */
    if (p->who_am_i == sim->world.my_player && !p->shimmering)
        return tr_world_switch_tiles(sim, p->position, p->width, p->height,
                                     p->old_position, 1);
    return TR_TICK_OK;
}

int tr_tick_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_switch_tiles(sim, slot);
}

/* ---- PressurePlateHelper (GameContent/PressurePlateHelper.cs) ----------
 * Weighted pressure plates (TileID.Sets.PressurePlate == -3, type 428).
 * PressurePlatesPressed is a Dictionary<Point, bool[]> in the checkpoint;
 * the port mirrors it with .NET Dictionary entry order (a removed slot is
 * reused LIFO, enumeration walks entries 0..count-1) and rewrites the
 * checkpoint dictionary after each change. PlayerLastPosition is a static
 * outside the checkpoint: Zero at a tape's start, kept per sim after. */

enum { PP_CAP = 64, PP_POOL = 60, PP_LAST_POOL = 61, PP_PLAYERS = 255 };

typedef struct {
    int32_t x, y;
    int32_t next; /* .NET entry.next: >= -1 used, < -1 free-list link */
    uint8_t pressed[PP_PLAYERS];
} pp_entry_t;

typedef struct {
    int loaded;
    const tr_ck_value_t *loaded_from;
    pp_entry_t e[PP_CAP];
    int32_t count;
    int32_t free_list;
    int32_t free_count;
    tr_ck_value_t keys[PP_CAP];
    tr_ck_value_t vals[PP_CAP];
    tr_ck_value_t bools[PP_CAP][PP_PLAYERS];
    int32_t lens[PP_CAP];
    char val_type[256];
} pp_pool_t;

/* PlayerLastPosition (pool id 61): every tick writes it, so it stays apart
 * from the 650 KB dictionary mirror above, which only plates need. */
typedef struct {
    int last_ready;
    float last_x[PP_PLAYERS];
    float last_y[PP_PLAYERS];
} pp_last_t;

static tr_ck_value_t *pp_dict(tr_tick_sim_t *sim)
{
    int32_t sct, i;

    if (!sim->ck)
        return NULL;
    for (sct = 0; sct < TR_TICK_BIN_SECTION_COUNT; sct++) {
        tr_ck_section_t *sec = &sim->ck->bin_section[sct];
        for (i = 0; i < sec->field_count; i++)
            if (sec->fields[i].name
                && strcmp(sec->fields[i].name,
                          "Terraria.GameContent.PressurePlateHelper.PressurePlatesPressed") == 0)
                return &sec->fields[i].value;
    }
    return NULL;
}

/* The second generic argument of the dictionary's CLR name: bool[]'s
 * assembly-qualified name, the wire type of each value. */
static int pp_value_type(const tr_ck_value_t *d, char *out, size_t cap)
{
    const char *s = d->u.dict.type_name;
    int32_t n = d->u.dict.type_len, i, depth = 0, arg = -1, start = -1;

    if (!s)
        return -1;
    for (i = 0; i < n; i++) {
        if (s[i] == '[') {
            depth++;
            if (depth == 2) {
                arg++;
                if (arg == 1)
                    start = i + 1;
            }
        } else if (s[i] == ']') {
            if (depth == 2 && arg == 1 && start >= 0) {
                size_t len = (size_t)(i - start);
                if (len + 1 > cap)
                    return -1;
                memcpy(out, s + start, len);
                out[len] = 0;
                return 0;
            }
            depth--;
        }
    }
    return -1;
}

static pp_pool_t *pp_load(tr_tick_sim_t *sim, tr_ck_value_t **dict_out)
{
    pp_pool_t *p = (pp_pool_t *)sim->pool_ptr[PP_POOL];
    tr_ck_value_t *d = pp_dict(sim);
    int32_t k, j;

    if (d && d->kind != TR_CK_KIND_DICT)
        d = NULL;
    *dict_out = d;
    if (!p)
        p = (pp_pool_t *)tr_tick_sim_pool(sim, PP_POOL, sizeof(pp_pool_t));
    if (!p) {
        tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "pressure plate pool");
        return NULL;
    }
    if (p->loaded && (!d || d->u.dict.keys == p->keys))
        return p;
    p->count = 0;
    p->free_list = -1;
    p->free_count = 0;
    if (!d) {
        /* The tick schema does not carry the static: a tape's oracle
         * process starts with it empty. */
        p->loaded = 1;
        return p;
    }
    /* First touch since load: entries in dictionary order, no holes. */
    if (d->n > PP_CAP) {
        tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                         "UNIMPLEMENTED %d pressed plates PressurePlateHelper.cs:11", (int)d->n);
        return NULL;
    }
    if (pp_value_type(d, p->val_type, sizeof(p->val_type)) != 0) {
        tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "PressurePlatesPressed dict type");
        return NULL;
    }
    for (k = 0; k < d->n; k++) {
        const tr_ck_value_t *key = &d->u.dict.keys[k];
        const tr_ck_value_t *val = &d->u.dict.vals[k];
        if (key->kind != TR_CK_KIND_POINT || val->kind != TR_CK_KIND_ARRAY || val->n != PP_PLAYERS) {
            tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "PressurePlatesPressed entry %d", (int)k);
            return NULL;
        }
        p->e[k].x = key->u.point.x;
        p->e[k].y = key->u.point.y;
        p->e[k].next = -1;
        for (j = 0; j < PP_PLAYERS; j++)
            p->e[k].pressed[j] = val->u.seq.items[j].b;
        p->count++;
    }
    p->loaded = 1;
    return p;
}

/* Rewrite the checkpoint dictionary in enumeration order. */
static void pp_store(pp_pool_t *p, tr_ck_value_t *d)
{
    int32_t i, n = 0, j;

    if (!d)
        return;
    for (i = 0; i < p->count; i++) {
        tr_ck_value_t *v;
        if (p->e[i].next < -1)
            continue;
        memset(&p->keys[n], 0, sizeof(p->keys[n]));
        p->keys[n].kind = TR_CK_KIND_POINT;
        p->keys[n].u.point.x = p->e[i].x;
        p->keys[n].u.point.y = p->e[i].y;
        v = &p->vals[n];
        memset(v, 0, sizeof(*v));
        v->kind = TR_CK_KIND_ARRAY;
        v->n = PP_PLAYERS;
        v->u.seq.type_name = p->val_type;
        v->u.seq.type_len = (int32_t)strlen(p->val_type);
        v->u.seq.rank = 1;
        p->lens[n] = PP_PLAYERS;
        v->u.seq.lengths = &p->lens[n];
        v->u.seq.items = p->bools[n];
        for (j = 0; j < PP_PLAYERS; j++) {
            memset(&p->bools[n][j], 0, sizeof(p->bools[n][j]));
            p->bools[n][j].kind = TR_CK_KIND_BOOL;
            p->bools[n][j].b = p->e[i].pressed[j];
        }
        n++;
    }
    d->kind = TR_CK_KIND_DICT;
    d->u.dict.keys = p->keys;
    d->u.dict.vals = p->vals;
    d->n = n;
}

static int32_t pp_find(const pp_pool_t *p, int32_t x, int32_t y)
{
    int32_t i;
    for (i = 0; i < p->count; i++)
        if (p->e[i].next >= -1 && p->e[i].x == x && p->e[i].y == y)
            return i;
    return -1;
}

/* PokeLocation PressurePlateHelper.cs 136-143. */
static int pp_poke(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    sim->world.wiring_block_player_teleportation_for_one_iteration = 1;
    return tr_wiring_hit_switch(sim, x, y);
}

/* MoveInto PressurePlateHelper.cs 98-111. */
int tr_world_pplate_move_into(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t player)
{
    tr_ck_value_t *d;
    pp_pool_t *p = pp_load(sim, &d);
    int32_t i;

    if (!p)
        return TR_TICK_ERR_STATE;
    if (player < 0 || player >= PP_PLAYERS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "plate player %d", (int)player);
    i = pp_find(p, x, y);
    if (i >= 0) {
        p->e[i].pressed[player] = 1;
        pp_store(p, d);
        return TR_TICK_OK;
    }
    if (p->free_count > 0) {
        i = p->free_list;
        p->free_list = -3 - p->e[i].next;
        p->free_count--;
    } else {
        if (p->count >= PP_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED pressed plate cap PressurePlateHelper.cs:119");
        i = p->count++;
    }
    p->e[i].x = x;
    p->e[i].y = y;
    p->e[i].next = -1;
    memset(p->e[i].pressed, 0, sizeof(p->e[i].pressed));
    p->e[i].pressed[player] = 1;
    pp_store(p, d);
    return pp_poke(sim, x, y);
}

static void pp_remove(pp_pool_t *p, int32_t i)
{
    /* Dictionary.Remove: entry.next = StartOfFreeList(-3) - _freeList. */
    p->e[i].next = -3 - p->free_list;
    p->free_list = i;
    p->free_count++;
}

/* MoveAwayFrom PressurePlateHelper.cs 113-134. */
int tr_world_pplate_move_away_from(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t player)
{
    tr_ck_value_t *d;
    pp_pool_t *p = pp_load(sim, &d);
    int32_t i, j;

    if (!p)
        return TR_TICK_ERR_STATE;
    if (player < 0 || player >= PP_PLAYERS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "plate player %d", (int)player);
    i = pp_find(p, x, y);
    if (i < 0)
        return TR_TICK_OK;
    p->e[i].pressed[player] = 0;
    for (j = 0; j < PP_PLAYERS; j++)
        if (p->e[i].pressed[j])
            break;
    if (j < PP_PLAYERS) {
        pp_store(p, d);
        return TR_TICK_OK;
    }
    pp_remove(p, i);
    pp_store(p, d);
    return pp_poke(sim, x, y);
}

/* DestroyPlate PressurePlateHelper.cs 82-88 (WorldGen.cs 47769). */
int tr_world_pplate_destroy(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_ck_value_t *d;
    pp_pool_t *p = pp_load(sim, &d);
    int32_t i;

    if (!p)
        return TR_TICK_ERR_STATE;
    i = pp_find(p, x, y);
    if (i < 0)
        return TR_TICK_OK;
    pp_remove(p, i);
    pp_store(p, d);
    return pp_poke(sim, x, y);
}

/* PlayerLastPosition[who] (PressurePlateHelper.cs 14): Zero at load. */
int tr_world_pplate_last_position(tr_tick_sim_t *sim, int32_t who, float *x, float *y)
{
    pp_last_t *p = (pp_last_t *)sim->pool_ptr[PP_LAST_POOL];

    *x = 0.0f;
    *y = 0.0f;
    if (!p || !p->last_ready || who < 0 || who >= PP_PLAYERS)
        return TR_TICK_OK;
    *x = p->last_x[who];
    *y = p->last_y[who];
    return TR_TICK_OK;
}

int tr_world_pplate_set_last_position(tr_tick_sim_t *sim, int32_t who, float x, float y)
{
    pp_last_t *p = (pp_last_t *)sim->pool_ptr[PP_LAST_POOL];

    if (!p)
        p = (pp_last_t *)tr_tick_sim_pool(sim, PP_LAST_POOL, sizeof(pp_last_t));
    if (!p)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "pressure plate pool");
    if (who < 0 || who >= PP_PLAYERS)
        return TR_TICK_OK;
    if (!p->last_ready) {
        memset(p->last_x, 0, sizeof(p->last_x));
        memset(p->last_y, 0, sizeof(p->last_y));
        p->last_ready = 1;
    }
    p->last_x[who] = x;
    p->last_y[who] = y;
    return TR_TICK_OK;
}

void tr_world_pplate_sim_reset(tr_tick_sim_t *sim)
{
    pp_pool_t *p = sim ? (pp_pool_t *)sim->pool_ptr[PP_POOL] : NULL;
    pp_last_t *l = sim ? (pp_last_t *)sim->pool_ptr[PP_LAST_POOL] : NULL;
    if (p)
        p->loaded = 0;
    if (l)
        l->last_ready = 0;
}
