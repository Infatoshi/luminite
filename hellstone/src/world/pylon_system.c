/* Exact port of TeleportPylonsSystem.Update and
 * UpdatePylonsListAndBroadcastChanges.
 * Oracle: TeleportPylonsSystem.cs 27-86. Main.UpdateTime Main.cs 56372.
 * RequestImmediateUpdate (cs 43-48) is the same rebuild with cooldown
 * forced to int.MaxValue; place/kill call it from TETeleportationPylon.
 * BroadcastOrLoopback on netMode 0 SendToSelf, and PylonWasAdded/Removed
 * Deserialize returns false under Main.dedServ (NetTeleportPylonModule.cs 40-57),
 * so add/remove loopback does not mutate the lists. No Main.rand. */

#include "terraria/world/pylon_system.h"

#include "world_update_priv.h"

#include "terraria/tick_checkpoint.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

enum { TR_PYLON_CAP = 16 };

/* Two buffers: after the swap _pylonsOld may still point at the list the
 * previous rebuild wrote. Per-sim (tr_tick_sim_pool TR_WPOOL_PYLONS): the
 * checkpoint lists point into it after the call. */
typedef struct {
    tr_ck_value_t objs[2][TR_PYLON_CAP];
    tr_ck_value_t fields[2][TR_PYLON_CAP][2];
    int buf;
} pylon_pool_t;

static const char *const k_pylon_info_names[2] = {
    "PositionInTiles",
    "TypeOfPylon"
};

static const char k_pylon_info_clr[] = "Terraria.GameContent.TeleportPylonInfo";
/* Enums encode the AssemblyQualifiedName (LuminiteStateLogEncoder.cs 301). */
static const char k_pylon_type_clr[] =
    "Terraria.GameContent.TeleportPylonType, tModLoader, Version=1.4.4.9, Culture=neutral, PublicKeyToken=null";

static tr_ck_value_t *section_field(tr_tick_sim_t *sim, int sec_i, const char *name)
{
    tr_ck_section_t *sec;
    int32_t i;

    if (!sim || !sim->ck || !name)
        return NULL;
    if (sec_i < 0 || sec_i >= TR_TICK_BIN_SECTION_COUNT)
        return NULL;
    sec = &sim->ck->bin_section[sec_i];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static int type_name_is(const tr_ck_value_t *v, const char *want)
{
    int32_t n;
    const char *s;

    if (!v || !want)
        return 0;
    s = v->u.object.type_name;
    n = v->u.object.type_len;
    if (!s)
        return 0;
    if (n < 0)
        return 0;
    if ((int32_t)strlen(want) != n)
        return 0;
    return memcmp(s, want, (size_t)n) == 0;
}

static int type_name_has(const tr_ck_value_t *v, const char *needle)
{
    int32_t n;
    const char *s;
    size_t needle_n;

    if (!v || !needle)
        return 0;
    s = v->u.object.type_name;
    n = v->u.object.type_len;
    if (!s || n <= 0)
        return 0;
    needle_n = strlen(needle);
    if (needle_n == 0 || (size_t)n < needle_n)
        return 0;
    {
        int32_t i;
        int32_t last = n - (int32_t)needle_n;
        for (i = 0; i <= last; i++) {
            if (memcmp(s + i, needle, needle_n) == 0)
                return 1;
        }
    }
    return 0;
}

static int te_type_byte(const tr_ck_value_t *te, uint8_t *out)
{
    tr_ck_value_t *f;

    f = obj_field((tr_ck_value_t *)te, "type");
    if (!f)
        return 0;
    if (f->kind == TR_CK_KIND_U8) {
        *out = f->u8v;
        return 1;
    }
    if (f->kind == TR_CK_KIND_I32) {
        if (f->u.i32 < 0 || f->u.i32 > 255)
            return 0;
        *out = (uint8_t)f->u.i32;
        return 1;
    }
    if (f->kind == TR_CK_KIND_I8) {
        *out = (uint8_t)f->i8v;
        return 1;
    }
    return 0;
}

static int te_position(const tr_ck_value_t *te, int16_t *x, int16_t *y)
{
    tr_ck_value_t *f;

    f = obj_field((tr_ck_value_t *)te, "Position");
    if (!f || f->kind != TR_CK_KIND_POINT16)
        return 0;
    *x = f->u.point16.x;
    *y = f->u.point16.y;
    return 1;
}

static int try_pylon_type_from_tiles(const tr_tick_sim_t *sim, int16_t x, int16_t y,
                                     int32_t *out_type)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t style;

    /* TETeleportationPylon.TryGetPylonTypeFromTileCoords. cs 173-182. */
    if (!wu_in_array(w, x, y))
        return 0;
    if (!wu_active(w, x, y) || wu_type(w, x, y) != 597)
        return 0;
    style = wu_frame_x(w, x, y) / 54;
    *out_type = style;
    return 1;
}

static int fill_pylon_info(tr_ck_value_t *dst, tr_ck_value_t fields[2],
                           const tr_ck_value_t *tmpl, int16_t x, int16_t y,
                           int32_t pylon_type)
{
    memset(dst, 0, sizeof(*dst));
    memset(fields, 0, sizeof(tr_ck_value_t) * 2);
    dst->kind = TR_CK_KIND_OBJECT;
    dst->n = 2;
    if (tmpl && tmpl->kind == TR_CK_KIND_OBJECT && tmpl->n >= 2
        && tmpl->u.object.names && tmpl->u.object.fields) {
        dst->u.object.type_name = tmpl->u.object.type_name;
        dst->u.object.type_len = tmpl->u.object.type_len;
        dst->u.object.names = tmpl->u.object.names;
        if (tmpl->u.object.fields[0].kind == TR_CK_KIND_POINT16)
            fields[0] = tmpl->u.object.fields[0];
        else
            fields[0].kind = TR_CK_KIND_POINT16;
        if (tmpl->u.object.fields[1].kind == TR_CK_KIND_ENUM)
            fields[1] = tmpl->u.object.fields[1];
        else
            fields[1].kind = TR_CK_KIND_ENUM;
    } else {
        dst->u.object.type_name = k_pylon_info_clr;
        dst->u.object.type_len = (int32_t)(sizeof(k_pylon_info_clr) - 1);
        dst->u.object.names = (const char **)k_pylon_info_names;
        fields[0].kind = TR_CK_KIND_POINT16;
        fields[1].kind = TR_CK_KIND_ENUM;
        fields[1].u.enumv.type_name = k_pylon_type_clr;
        fields[1].u.enumv.type_len = (int32_t)(sizeof(k_pylon_type_clr) - 1);
    }
    fields[0].kind = TR_CK_KIND_POINT16;
    fields[0].u.point16.x = x;
    fields[0].u.point16.y = y;
    fields[1].kind = TR_CK_KIND_ENUM;
    fields[1].u.enumv.raw = pylon_type;
    if (!fields[1].u.enumv.type_name) {
        fields[1].u.enumv.type_name = k_pylon_type_clr;
        fields[1].u.enumv.type_len = (int32_t)(sizeof(k_pylon_type_clr) - 1);
    }
    dst->u.object.fields = fields;
    return 0;
}

static int rebuild_pylon_lists(tr_tick_sim_t *sim)
{
    tr_ck_value_t *sys;
    tr_ck_value_t *pylons;
    tr_ck_value_t *pylons_old;
    tr_ck_value_t *bypos;
    tr_ck_value_t tmp;
    int16_t xs[TR_PYLON_CAP];
    int16_t ys[TR_PYLON_CAP];
    int32_t types[TR_PYLON_CAP];
    int32_t found = 0;
    int32_t i;
    const tr_ck_value_t *tmpl = NULL;
    uint8_t my_id;

    /* UpdatePylonsListAndBroadcastChanges. TeleportPylonsSystem.cs 51-86.
     * Section 0 is the world blob; same lookup as tr_tick_sim_world_field
     * without pulling tick_sim.o into libhellstone.a. */
    sys = section_field(sim, 0, "Main.PylonSystem");
    if (!sys || sys->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.PylonSystem missing TeleportPylonsSystem.cs:51");
    pylons = obj_field(sys, "_pylons");
    pylons_old = obj_field(sys, "_pylonsOld");
    if (!pylons || !pylons_old)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "PylonSystem lists missing TeleportPylonsSystem.cs:53");
    if (pylons->kind != TR_CK_KIND_LIST && pylons->kind != TR_CK_KIND_NULL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "PylonSystem._pylons kind TeleportPylonsSystem.cs:53");
    if (pylons_old->kind != TR_CK_KIND_LIST && pylons_old->kind != TR_CK_KIND_NULL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "PylonSystem._pylonsOld kind TeleportPylonsSystem.cs:53");

    my_id = sim->world.tile_entities_te_teleportation_pylon_my_entity_id;
    bypos = section_field(sim, 3, "TileEntity.ByPosition");
    if (!bypos)
        bypos = section_field(sim, 3, "Terraria.DataStructures.TileEntity.ByPosition");
    if (bypos && bypos->kind == TR_CK_KIND_DICT && bypos->n > 0) {
        if (!bypos->u.dict.vals)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "ByPosition vals missing TeleportPylonsSystem.cs:55");
        for (i = 0; i < bypos->n; i++) {
            tr_ck_value_t *te = &bypos->u.dict.vals[i];
            uint8_t te_type = 0;
            int16_t px = 0;
            int16_t py = 0;
            int32_t ptype = 0;

            if (te->kind != TR_CK_KIND_OBJECT)
                continue;
            if (!te_type_byte(te, &te_type))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "TE type missing TeleportPylonsSystem.cs:59");
            if (te_type != my_id) {
                if (type_name_has(te, "Pylon")
                    && !type_name_is(te, "Terraria.GameContent.Tile_Entities.TETeleportationPylon"))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented IPylonTileEntity TeleportPylonsSystem.cs:59");
                continue;
            }
            if (!te_position(te, &px, &py))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "TE Position missing TeleportPylonsSystem.cs:61");
            if (!try_pylon_type_from_tiles(sim, px, py, &ptype))
                continue;
            if (found >= TR_PYLON_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented pylon cap TeleportPylonsSystem.cs:74");
            xs[found] = px;
            ys[found] = py;
            types[found] = ptype;
            found++;
        }
    } else if (bypos && bypos->kind != TR_CK_KIND_DICT && bypos->kind != TR_CK_KIND_NULL
               && bypos->n != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ByPosition kind TeleportPylonsSystem.cs:55");
    }

    tmp = *pylons;
    *pylons = *pylons_old;
    *pylons_old = tmp;

    if (pylons->kind == TR_CK_KIND_NULL) {
        pylons->kind = TR_CK_KIND_LIST;
        pylons->n = 0;
        pylons->u.seq.type_name = pylons_old->u.seq.type_name;
        pylons->u.seq.type_len = pylons_old->u.seq.type_len;
        pylons->u.seq.items = NULL;
        pylons->u.seq.rank = 1;
    }
    if (pylons_old->kind == TR_CK_KIND_OBJECT
        || (pylons_old->kind == TR_CK_KIND_LIST && pylons_old->n > 0
            && pylons_old->u.seq.items
            && pylons_old->u.seq.items[0].kind == TR_CK_KIND_OBJECT))
        tmpl = &pylons_old->u.seq.items[0];
    else if (tmp.kind == TR_CK_KIND_LIST && tmp.n > 0 && tmp.u.seq.items
             && tmp.u.seq.items[0].kind == TR_CK_KIND_OBJECT)
        tmpl = &tmp.u.seq.items[0];

    pylons->kind = TR_CK_KIND_LIST;
    pylons->n = 0;
    if (found > 0) {
        pylon_pool_t *pp = (pylon_pool_t *)tr_tick_sim_pool(sim, TR_WPOOL_PYLONS,
                                                             sizeof(pylon_pool_t));
        if (!pp)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "pylon pool");
        pp->buf ^= 1;
        pylons->u.seq.items = pp->objs[pp->buf];
        if (!pylons->u.seq.type_name && pylons_old->kind == TR_CK_KIND_LIST) {
            pylons->u.seq.type_name = pylons_old->u.seq.type_name;
            pylons->u.seq.type_len = pylons_old->u.seq.type_len;
        }
        if (!pylons->u.seq.type_name && tmpl && tmpl->u.object.type_name) {
            pylons->u.seq.type_name = tmpl->u.object.type_name;
            pylons->u.seq.type_len = tmpl->u.object.type_len;
        }
        for (i = 0; i < found; i++) {
            fill_pylon_info(&pp->objs[pp->buf][i], pp->fields[pp->buf][i], tmpl,
                            xs[i], ys[i], types[i]);
            pylons->n = i + 1;
        }
    }

    /* Enumerable Except + BroadcastOrLoopback. TeleportPylonsSystem.cs 78-85.
     * netMode 0 SendToSelf; PylonWasAdded/Removed returns false on dedServ. */

    sim->world.pylon_system.pylons = pylons->n;
    sim->world.pylon_system.pylons_old = (pylons_old->kind == TR_CK_KIND_LIST
                                          || pylons_old->kind == TR_CK_KIND_ARRAY)
        ? pylons_old->n : 0;
    return TR_TICK_OK;
}

int tr_pylon_system_update(tr_tick_sim_t *sim)
{
    int32_t cd;

    /* TeleportPylonsSystem.Update. TeleportPylonsSystem.cs 27-37. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    cd = sim->world.pylon_system.cooldown_for_updating_pylons_list;
    if (cd > 0) {
        sim->world.pylon_system.cooldown_for_updating_pylons_list = cd - 1;
        return TR_TICK_OK;
    }
    sim->world.pylon_system.cooldown_for_updating_pylons_list = INT32_MAX;
    return rebuild_pylon_lists(sim);
}

int tr_pylon_system_request_immediate_update(tr_tick_sim_t *sim)
{
    /* TeleportPylonsSystem.RequestImmediateUpdate TeleportPylonsSystem.cs 43-49. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    sim->world.pylon_system.cooldown_for_updating_pylons_list = INT32_MAX;
    return rebuild_pylon_lists(sim);
}

int tr_pylon_system_has_type(tr_tick_sim_t *sim, int32_t pylon_type, int *has)
{
    /* TeleportPylonsSystem.HasPylonOfType TeleportPylonsSystem.cs 40. */
    tr_ck_value_t *sys = section_field(sim, 0, "Main.PylonSystem");
    tr_ck_value_t *pylons;
    int32_t i;

    *has = 0;
    if (!sys || sys->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.PylonSystem missing TeleportPylonsSystem.cs:40");
    pylons = obj_field(sys, "_pylons");
    if (!pylons || pylons->kind == TR_CK_KIND_NULL)
        return TR_TICK_OK;
    if (pylons->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "PylonSystem._pylons kind TeleportPylonsSystem.cs:40");
    for (i = 0; i < pylons->n; i++) {
        tr_ck_value_t *t = &pylons->u.seq.items[i];
        if (t->kind != TR_CK_KIND_OBJECT || t->n < 2)
            continue;
        if (t->u.object.fields[1].kind == TR_CK_KIND_ENUM
            && t->u.object.fields[1].u.enumv.raw == pylon_type)
            *has = 1;
    }
    return TR_TICK_OK;
}
