/* Main.expertMode / Main.masterMode. Main.cs 2645-2673; GameModeData.cs 6-48
 * (Expert and Master set IsExpertMode, Master sets IsMasterMode). */

#include "terraria/world/game_mode.h"

#include <string.h>

/* Declared in tick_checkpoint.h; defined here so libhellstone, which has
 * no src/tick objects, links the src/world files that call it. */
tr_ck_field_t *tr_tick_ck_bin_field(tr_tick_checkpoint_t *ck, int32_t sec, const char *name)
{
    tr_ck_section_t *s;
    int32_t i, k;
    if (!ck || !name || sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return NULL;
    s = &ck->bin_section[sec];
    for (k = 0; k < ck->bin_memo_n; k++) {
        if (ck->bin_memo[k].name != name || ck->bin_memo[k].sec != sec)
            continue;
        i = ck->bin_memo[k].idx;
        if (i < 0)
            return NULL;
        if (i < s->field_count && s->fields[i].name)
            return &s->fields[i];
        break;
    }
    for (i = 0; i < s->field_count; i++)
        if (s->fields[i].name && strcmp(s->fields[i].name, name) == 0)
            break;
    if (k == ck->bin_memo_n && ck->bin_memo_n < (int32_t)(sizeof(ck->bin_memo) / sizeof(ck->bin_memo[0]))) {
        ck->bin_memo[k].name = name;
        ck->bin_memo[k].sec = sec;
        ck->bin_memo[k].idx = i < s->field_count ? i : -1;
        ck->bin_memo_n++;
    }
    return i < s->field_count ? &s->fields[i] : NULL;
}

int32_t tr_main_game_mode(const tr_tick_sim_t *sim)
{
    const tr_ck_json_t *id;
    int32_t i;
    if (!sim || !sim->ck || !sim->ck->identity.json)
        return 0;
    id = sim->ck->identity.json;
    if (id->kind != TR_CK_JSON_OBJECT)
        return 0;
    for (i = 0; i < id->count; i++) {
        if (!id->keys[i] || strcmp(id->keys[i], "game_mode") != 0)
            continue;
        return id->items[i].kind == TR_CK_JSON_I64 ? (int32_t)id->items[i].i64 : 0;
    }
    return 0;
}

/* A bool? field: 1 when it holds a value (stored in *v), 0 when null or
 * absent. */
static int nullable_bool(const tr_tick_sim_t *sim, const char *name, int *v)
{
    int32_t s;
    if (!sim || !sim->ck)
        return 0;
    for (s = 0; s < TR_TICK_BIN_SECTION_COUNT; s++) {
        /* the first section that has the field */
        const tr_ck_field_t *fl = tr_tick_ck_bin_field(sim->ck, s, name);
        const tr_ck_value_t *x;
        if (!fl)
            continue;
        x = &fl->value;
        if (x->kind == TR_CK_KIND_NULLABLE)
            x = x->u.inner;
        if (!x || x->kind != TR_CK_KIND_BOOL)
            return 0;
        *v = x->b ? 1 : 0;
        return 1;
    }
    return 0;
}

static int has_override(const tr_tick_sim_t *sim, const char *name, uint8_t bound, int *v)
{
    if (nullable_bool(sim, name, v))
        return 1;
    /* No section copy: the bound bool can only say true. */
    if (bound) {
        *v = 1;
        return 1;
    }
    return 0;
}

int tr_main_expert_mode(const tr_tick_sim_t *sim)
{
    int v;
    int32_t gm;
    if (has_override(sim, "Main._overrideForExpertMode",
                     sim->world.override_for_expert_mode, &v))
        return v;
    if (sim->world.get_good_world)
        return 1;
    gm = tr_main_game_mode(sim);
    return gm == 1 || gm == 2;
}

void tr_main_bind_game_mode(tr_tick_sim_t *sim)
{
    int v;
    int32_t gm;
    if (!sim)
        return;
    gm = tr_main_game_mode(sim);
    if (!nullable_bool(sim, "Main._overrideForExpertMode", &v))
        sim->world.override_for_expert_mode =
            (uint8_t)(sim->world.get_good_world || gm == 1 || gm == 2);
    if (!nullable_bool(sim, "Main._overrideForMasterMode", &v))
        sim->world.override_for_master_mode =
            (uint8_t)(gm == 2 || (sim->world.get_good_world && (gm == 1 || gm == 2)));
}

int tr_main_master_mode(const tr_tick_sim_t *sim)
{
    int v;
    int32_t gm;
    if (has_override(sim, "Main._overrideForMasterMode",
                     sim->world.override_for_master_mode, &v))
        return v;
    gm = tr_main_game_mode(sim);
    if (sim->world.get_good_world && (gm == 1 || gm == 2))
        return 1;
    return gm == 2;
}
