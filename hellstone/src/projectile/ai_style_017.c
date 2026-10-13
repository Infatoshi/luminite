/* Exact port of Projectile.VanillaAI aiStyle 17 (ProjAIStyleID.GraveMarker).
 * Oracle: Projectile.cs 18859-18901 inline body, OnTileCollide 14912-14917.
 * Census ai_styles.json projectile style=17.
 *
 * Supported types: 43 (Tombstone), 201-205, 527-531. Other GraveMarker
 * types fail closed. Placement is TileObject.CanPlace/Place of tile 85
 * (TileObject.cs 24-141 / 145-683) with Sign.ReadSign after a successful
 * place. Dust, lighting, net, and sound are presentation; dedServ plus
 * netMode 0 skip them before RNG.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <string.h>

enum {
    TR_TILE_TOMBSTONE = 85,
    TR_TOMB_WIDTH = 2,
    TR_TOMB_HEIGHT = 2,
    TR_TOMB_ORIGIN_Y = 1,
    TR_TOMB_COORD_FULL_WIDTH = 36,
    TR_SIGN_LAYOUT_N = 3
};

static const int32_t k_style17_types[] = {
    43, 201, 202, 203, 204, 205, 527, 528, 529, 530, 531
};

int tr_projectile_style17_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style17_types) / sizeof(k_style17_types[0]); i++) {
        if (k_style17_types[i] == type)
            return 1;
    }
    return 0;
}

static int tomb_style(int32_t type)
{
    /* Projectile.cs 18879-18884. */
    if (type >= 201 && type <= 205)
        return type - 200;
    if (type >= 527 && type <= 531)
        return type - 527 + 6;
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    uint32_t bits;
    if (!tile_in_world(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static uint16_t tile_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int32_t block_type(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    uint32_t bits;
    int32_t sl;
    if (!tile_in_world(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if (bits & TR_STATE_HALF_BLOCK)
        return 1;
    sl = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    if (sl > 0)
        return sl + 1;
    return 0;
}

static int table_solid(tr_tick_sim_t *sim, int32_t t)
{
    if (t < 0 || t >= 699)
        return 0;
    return sim->world.tile_solid[t] && sim->world.tile_solid_top[t];
}

static int main_solid(tr_tick_sim_t *sim, int32_t t)
{
    if (t < 0 || t >= 699)
        return 0;
    return sim->world.tile_solid[t] ? 1 : 0;
}

static int main_solid_top(tr_tick_sim_t *sim, int32_t t)
{
    if (t < 0 || t >= 699)
        return 0;
    return sim->world.tile_solid_top[t] ? 1 : 0;
}

static int main_no_attach(tr_tick_sim_t *sim, int32_t t)
{
    if (t < 0 || t >= 699)
        return 0;
    return sim->world.tile_no_attach[t] ? 1 : 0;
}

static int main_table(tr_tick_sim_t *sim, int32_t t)
{
    if (t < 0 || t >= 699)
        return 0;
    return sim->world.tile_table[t] ? 1 : 0;
}

static int main_cut(tr_tick_sim_t *sim, int32_t t)
{
    if (t < 0 || t >= 699)
        return 0;
    return sim->world.tile_cut[t] ? 1 : 0;
}

static int liquid_place_tomb(const tr_world_t *w, int32_t x, int32_t y)
{
    /* TileObjectData.LiquidPlace for tile 85. TileObjectData.cs 1658.
     * LavaPlacement NotAllowed, WaterPlacement Allowed, LavaDeath false. */
    size_t id;
    uint8_t amount;
    uint8_t ltype;
    if (!tile_in_world(w, x, y) || !w->liquid)
        return 0;
    id = tr_tile_id(w, x, y);
    amount = w->liquid[id].amount;
    ltype = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
    if (amount > 0) {
        if (ltype == 1)
            return 0;
        return 1;
    }
    if (ltype == 1)
        return 1;
    return 1;
}

static int cell_occupied(tr_tick_sim_t *sim, const tr_world_t *w,
                         int32_t x, int32_t y)
{
    /* TileObject.CanPlace 300. */
    int32_t t;
    if (!tile_active(w, x, y))
        return 0;
    t = (int32_t)tile_type(w, x, y);
    if (main_cut(sim, t) && t != 484 && t != 654)
        return 0;
    if (tr_tile_sets_breakable_when_placing(t))
        return 0;
    return 1;
}

static int anchor_bottom_ok(tr_tick_sim_t *sim, const tr_world_t *w,
                            int32_t x, int32_t y, int *ok)
{
    /* TileObject.CanPlace AnchorBottom 317-368. Tile 85: SolidTile |
     * SolidWithTop | Table | SolidSide, tileCount 2, checkStart 0. */
    int32_t t;
    int32_t bt;
    int flag5 = 0;

    *ok = 0;
    if (!tile_nactive(w, x, y))
        return TR_TICK_OK;
    t = (int32_t)tile_type(w, x, y);
    bt = block_type(w, x, y);
    if (main_solid(sim, t) && !main_solid_top(sim, t) && !main_no_attach(sim, t)
        && bt == 0)
        flag5 = 1;
    if (!flag5 && (tr_tile_sets_platforms(t) || table_solid(sim, t))) {
        if (tr_tile_sets_platforms(t)) {
            /* TileObject.cs 330-333: !halfBrick && WorldGen.PlatformProperTopFrame
             * (WorldGen.cs 51951-51962); platform frames are 18 wide
             * (TileObjectData.PlatformFrameWidth) (critters lane). */
            int32_t num = (int32_t)w->state[tr_tile_id(w, x, y)].frame_x / 18;
            int proper = !((num < 0 || num > 7) && (num < 12 || num > 16))
                || (num >= 25 && num <= 26);
            if (!(w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) && proper)
                flag5 = 1;
        } else {
            flag5 = 1;
        }
    }
    if (!flag5 && main_table(sim, t) && !tr_tile_sets_platforms(t) && bt == 0)
        flag5 = 1;
    if (!flag5 && main_solid(sim, t) && !main_solid_top(sim, t)) {
        if ((uint32_t)(bt - 4) <= 1u)
            flag5 = 1;
    }
    *ok = flag5;
    return TR_TICK_OK;
}

static int tomb_can_place(tr_tick_sim_t *sim, int32_t x, int32_t y, int *out)
{
    /* TileObject.CanPlace for type 85. TileObject.cs 145-683. onlyCheck
     * false, no alternates, RandomStyleRange 0. */
    const tr_world_t *w;
    int32_t tl_x;
    int32_t tl_y;
    int32_t max_x;
    int32_t max_y;
    int32_t i;
    int32_t valid = 0;
    int32_t anchors = 0;
    int rc;

    *out = 0;
    w = &sim->ck->world;
    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;
    tl_x = x;
    tl_y = y - TR_TOMB_ORIGIN_Y;
    if (tl_x < 0 || tl_x + TR_TOMB_WIDTH >= max_x || tl_y < 0
        || tl_y + TR_TOMB_HEIGHT >= max_y)
        return TR_TICK_OK;
    if (tl_x < 5 || tl_x + TR_TOMB_WIDTH > max_x - 5 || tl_y < 5
        || tl_y + TR_TOMB_HEIGHT > max_y - 5)
        return TR_TICK_OK;

    for (i = 0; i < TR_TOMB_WIDTH; i++) {
        int32_t j;
        for (j = 0; j < TR_TOMB_HEIGHT; j++) {
            int32_t tx = tl_x + i;
            int32_t ty = tl_y + j;
            if (!liquid_place_tomb(w, tx, ty) || cell_occupied(sim, w, tx, ty))
                continue;
            valid++;
        }
    }
    for (i = 0; i < TR_TOMB_WIDTH; i++) {
        int ok = 0;
        rc = anchor_bottom_ok(sim, w, tl_x + i, tl_y + TR_TOMB_HEIGHT, &ok);
        if (rc != TR_TICK_OK)
            return rc;
        if (ok)
            anchors++;
    }
    if (valid == TR_TOMB_WIDTH * TR_TOMB_HEIGHT && anchors == TR_TOMB_WIDTH)
        *out = 1;
    return TR_TICK_OK;
}

static int sign_read_and_text(tr_tick_sim_t *sim, int32_t i, int32_t j,
                              const tr_tick_projectile_t *proj)
{
    /* Sign.ReadSign CreateIfMissing true, then TextSign. Sign.cs 27-71.
     * Reads and writes the typed copy (sign lane); the object of a claimed
     * slot is built by tr_tick_sim_sign_store. */
    const tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t t;
    int32_t k;
    int32_t found = -1;
    int32_t rc;
    size_t id;
    const char *text;
    int32_t text_len;
    /* One field block per Main.sign slot: a shared block made every new
     * sign alias the previous ones. Pool 27 is shared with the store-side
     * builder (tr_tick_sim_pool keeps one allocation per id). */
    /* Per-sim pool 27 (tr_tick_sim_pool; npc-combat id table in npc_shell.c). */
    tr_ck_value_t (*s_fields_pool)[TR_SIGN_LAYOUT_N] =
        tr_tick_sim_pool(sim, 27, sizeof(tr_ck_value_t) * 1000 * TR_SIGN_LAYOUT_N);

    w = &sim->ck->world;
    if (!tile_in_world(w, i, j))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Sign.ReadSign OOB %d,%d Sign.cs 29", i, j);
    id = tr_tile_id(w, i, j);
    num = (int32_t)w->state[id].frame_x / 18;
    num2 = (int32_t)w->state[id].frame_y / 18;
    num %= 2;
    num3 = i - num;
    num4 = j - num2;
    if (!tile_in_world(w, num3, num4))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Sign.ReadSign top-left OOB Sign.cs 34");
    t = (int32_t)tile_type(w, num3, num4);
    if (t < 0 || t >= 699 || !sim->world.tile_sign[t]) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Sign.KillSign at %d,%d Sign.cs 35",
                                num3, num4);
    }

    /* Main.sign from the typed copy (sign lane). */
    if (!sim->sign.present || sim->sign.n < 1000)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.sign missing for ReadSign Sign.cs 40");

    /* First occupied slot at (num3, num4), Main.sign index order
     * Sign.cs 42-44. */
    for (k = 0; k < sim->sign.used; k++) {
        const tr_tick_sign_t *s = &sim->sign.slot[k];

        if (s->has_pos && s->x == num3 && s->y == num4) {
            found = s->index;
            break;
        }
    }
    if (found < 0) {
        int32_t slot;
        /* CreateIfMissing: claim the first null slot Sign.cs 46-56. The
         * tree object is built by tr_tick_sim_sign_store. */
        if (!s_fields_pool)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "sign fields pool");
        rc = tr_tick_sim_sign_claim(sim, num3, num4, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0)
            return TR_TICK_OK;
        found = slot;
    }

    /* Sign.TextSign. Sign.cs 66-71. Tile is active tombstone, so keep it. */
    {
        tr_tick_sign_t *s = tr_tick_sim_sign_at(sim, found);

        if (proj->misc_text >= 0 && proj->misc_text < sim->str_n) {
            text = sim->str_buf + sim->str_off[proj->misc_text];
            text_len = sim->str_len[proj->misc_text];
        } else {
            text = "";
            text_len = 0;
        }
        if (!s || !s->text_ok)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.sign[%d].text Sign.cs 71", found);
        if (text_len > TR_TICK_SIM_SIGN_TEXT_MAX)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "sign text too long Sign.cs 71");
        sim->sign.dirty = 1;
        s->text_touched = 1;
        s->text_len = text_len;
        if (text_len > 0)
            memcpy(s->text, text, (size_t)text_len);
    }
    /* Main.sign lives only in the typed copy; repack it on store. */
    tr_tick_collections_touch(sim->ck, "Main.sign");
    return TR_TICK_OK;
}

static int tomb_place(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t style)
{
    /* TileObject.Place for type 85. TileObject.cs 24-141. StyleHorizontal,
     * no HookPlaceOverride, FlattenAnchors false. */
    tr_world_t *w;
    int32_t tl_x;
    int32_t tl_y;
    int32_t num2;
    int32_t k;
    int32_t l;

    w = &sim->ck->world;
    tl_x = x;
    tl_y = y - TR_TOMB_ORIGIN_Y;
    for (k = 0; k < TR_TOMB_WIDTH; k++) {
        for (l = 0; l < TR_TOMB_HEIGHT; l++) {
            int32_t tx = tl_x + k;
            int32_t ty = tl_y + l;
            int32_t t;
            if (!tile_in_world(w, tx, ty) || !tile_active(w, tx, ty))
                continue;
            t = (int32_t)tile_type(w, tx, ty);
            if (t == 484)
                continue;
            if (!main_cut(sim, t) && !tr_tile_sets_breakable_when_placing(t))
                continue;
            /* TileObject.cs:71 WorldGen.KillTile(x, y): drops, DropBait,
             * seeds, framing (multi-tile partners too). */
            {
                int krc;
                tr_tick_dirty_bind(sim);
                krc = tr_tick_kill_tile(sim, tx, ty);
                tr_tick_dirty_unbind();
                if (krc != TR_TICK_OK)
                    return krc;
            }
        }
    }

    num2 = TR_TOMB_COORD_FULL_WIDTH * style;
    for (k = 0; k < TR_TOMB_WIDTH; k++) {
        int32_t num8 = num2 + k * 18;
        int32_t num9 = 0;
        for (l = 0; l < TR_TOMB_HEIGHT; l++) {
            int32_t tx = tl_x + k;
            int32_t ty = tl_y + l;
            size_t id;
            if (!tile_in_world(w, tx, ty))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "tombstone Place OOB TileObject.cs 82");
            id = tr_tile_id(w, tx, ty);
            if (!tile_active(w, tx, ty)) {
                /* write_tile_frame. WorldGen tile core, TileObject.cs 84-87. */
                w->state[id].bits |= TR_STATE_ACTIVE;
                w->state[id].frame_x = (int16_t)num8;
                w->state[id].frame_y = (int16_t)num9;
                w->tile_type[id] = (uint16_t)TR_TILE_TOMBSTONE;
                tr_tick_mark_tile_dirty(sim->ck, tx, ty);
            }
            num9 += 18;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_017(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num173;
    int32_t num174;
    int32_t style;
    int rc;
    int can = 0;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 17 has no sim");
    if (!tr_projectile_style17_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 17 type=%d Projectile.cs 18860",
                                (int)proj->type);
    }

    /* Projectile.cs 18861-18865. */
    if (proj->velocity.y == 0.0f)
        proj->velocity.x *= 0.98f;
    proj->rotation += proj->velocity.x * 0.1f;
    proj->velocity.y += 0.2f;
    if (sim->world.get_good_world) {
        float ax = proj->velocity.x < 0.0f ? -proj->velocity.x : proj->velocity.x;
        float ay = proj->velocity.y < 0.0f ? -proj->velocity.y : proj->velocity.y;
        if (ax + ay < 1.0f) {
            proj->damage = 0;
            proj->knock_back = 0.0f;
        }
    }

    /* Projectile.cs 18871-18872. */
    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    num173 = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2)) / 16.0f);
    num174 = tr_f32_to_i32((proj->position.y + (float)proj->height - 4.0f) / 16.0f);
    /* Projectile.cs 18876: Main.tile[num173, num174] == null. Native tiles
     * always exist; skip. */
    if (!sim->ck || !tile_in_world(&sim->ck->world, num173, num174))
        return TR_TICK_OK;

    style = tomb_style(proj->type);
    rc = tomb_can_place(sim, num173, num174, &can);
    if (rc != TR_TICK_OK)
        return rc;
    if (!can)
        return TR_TICK_OK;

    rc = tomb_place(sim, num173, num174, style);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 18891-18893. SendObjectPlacement and PlaySound skipped
     * under netMode 0 / dedServ. */
    rc = sign_read_and_text(sim, num173, num174, proj);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 18900. */
    return tr_projectile_kill(sim, proj);
}

int tr_projectile_ai_style_017_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 17 collide has no sim");
    if (!tr_projectile_style17_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 17 type=%d Projectile.cs 14912",
                                (int)proj->type);
    }

    /* Projectile.cs 14913-14917. */
    if (proj->velocity.x != last.x)
        proj->velocity.x = last.x * -0.75f;
    if (proj->velocity.y != last.y && (double)last.y > 1.5)
        proj->velocity.y = last.y * -0.7f;
    return TR_TICK_OK;
}
