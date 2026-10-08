/* Item.UpdateItem liquid arms. Item.cs MoveInWorld 49686-49861,
 * CheckLavaDeath 49552-49614, Shimmering 48972-48998.
 * WetCollision sets Collision.honey / Collision.shimmer; there is no
 * separate HoneyCollision or ShimmerCollision call. 1.4.4.9 has no
 * ItemID.Sets.ItemsThatFloat; wet items share the sinking gravity /
 * wetVelocity drag already applied in Item.UpdateItem.
 */

#include "terraria/dust_cull.h"
#include "terraria/item/item.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_tile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"

#include <string.h>

#define REQ(expr, msg) do { \
    if (!(expr)) return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s", (msg)); \
} while (0)

static void init_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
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

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

/* Item splash dust, Item.cs 49701-49835 (critters lane: real Dust.NewDust
 * so on-screen splashes run; culled ones land on Main.dust[6000]). */
static int splash_real_dust(tr_tick_sim_t *sim, const tr_tick_item_t *it, int32_t dtype,
                            int loops, float dy, int scale_assign, float scale_value,
                            float y_off)
{
    int i;
    for (i = 0; i < loops; i++) {
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, it->position.x - 6.0f,
                                 it->position.y + (float)(it->height / 2) + y_off,
                                 it->width + 12, 24, dtype, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, -0.0f, -dy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.5f, 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                     scale_assign ? scale_value
                                                  : tr_npc_dust_get_scale(sim, ds) * scale_value);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_i32(sim, ds, "alpha", 100);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Dust.dustWater Dust.cs 375-404 (no modded water styles). */
static int32_t item_dust_water(const tr_tick_sim_t *sim)
{
    switch (sim->world.water_style) {
    case 2: return 98;
    case 3: return 99;
    case 4: return 100;
    case 5: return 101;
    case 6: return 102;
    case 7: return 103;
    case 8: return 104;
    case 9: return 105;
    case 10: return 123;
    case 12: return 288;
    default: return 33;
    }
}

static int ck_set_color(tr_ck_value_t *obj, uint8_t r, uint8_t g, uint8_t b,
                        uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(obj, "color");
    if (!f || f->kind != TR_CK_KIND_COLOR)
        return -1;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return 0;
}

static int shimmer_dust_color(tr_tick_sim_t *sim, tr_ck_value_t *slot,
                              uint32_t site)
{
    int32_t pick;

    pick = tr_rng_next_max(&sim->main_rand, 6, site);
    switch (pick) {
    case 0:
        return ck_set_color(slot, 255, 255, 210, 255);
    case 1:
        return ck_set_color(slot, 190, 245, 255, 255);
    case 2:
        return ck_set_color(slot, 255, 150, 255, 255);
    default:
        return ck_set_color(slot, 190, 175, 255, 255);
    }
}

static int splash_enter_or_leave(tr_tick_sim_t *sim, const tr_tick_item_t *it,
                                 int lava_flag, int leaving)
{
    /* Item.cs 49701-49835. SoundEngine is skipped under dedServ. Shimmer
     * draws Main.rand.Next(6) after the culled NewDust. */
    int use_lava;

    use_lava = leaving ? (it->lava_wet ? 1 : 0) : lava_flag;
    if (use_lava)
        return splash_real_dust(sim, it, 35, 5, 1.5f, 1, 1.3f, -8.0f);
    if (it->shimmer_wet) {
        {
            int rc_dc = tr_dust_require_culled_near(sim, it->position.x, it->position.y,
                                                    it->width, it->height, 128,
                                                    "item_liquids.c shimmer splash");
            if (rc_dc != TR_TICK_OK)
                return rc_dc;
        }
        tr_ck_value_t *dusts;
        tr_ck_value_t *slot;
        tr_ck_value_t *f;
        int k;
        int sec;

        /* Item.cs 49702-49723. NewDust culls; Next(6) and dummy writes run. */
        if (!sim->ck)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] missing Item.cs 49704");
        sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
        if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] missing Item.cs 49704");
        dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
        if (!dusts || (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
            || dusts->n < 6001 || !dusts->u.seq.items)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] missing Item.cs 49704");
        slot = &dusts->u.seq.items[6000];
        for (k = 0; k < 10; k++) {
            f = ck_obj_field(slot, "velocity");
            if (f && f->kind == TR_CK_KIND_VEC2) {
                f->u.vec2.y -= 4.0f;
                f->u.vec2.x *= 2.5f;
            }
            f = ck_obj_field(slot, "scale");
            if (f && f->kind == TR_CK_KIND_F32)
                f->u.f32 = 0.8f;
            f = ck_obj_field(slot, "noGravity");
            if (f && f->kind == TR_CK_KIND_BOOL)
                f->b = 1u;
            if (shimmer_dust_color(sim, slot, 49709u) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].color missing Item.cs 49709");
        }
        return TR_TICK_OK;
    }
    if (it->honey_wet)
        return splash_real_dust(sim, it, 152, 5, 1.0f, 1, 1.3f, -8.0f);
    return splash_real_dust(sim, it, item_dust_water(sim), 10, 4.0f, 0, 0.8f,
                            leaving ? 0.0f : -8.0f); /* Item.cs 49813 has no -8. */
}

int tr_item_liquids_detect(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int lava;
    int wet_now;
    int rc;

    REQ(sim && it, "item liquid detect missing sim");
    REQ(sim->ck && sim->ck->world_owned && sim->ck->world.tile_type,
        "tick world tiles missing");
    init_collision_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    /* Item.cs 49686-49695. LavaCollision then WetCollision; honey/shimmer
     * flags are statics written by WetCollision, not separate calls. */
    lava = tr_collision_lava_collision(&ctx, pos, it->width, it->height);
    if (lava)
        it->lava_wet = 1;
    init_collision_ctx(sim, &ctx);
    wet_now = tr_collision_wet_collision(&ctx, pos, it->width, it->height);
    sim->world.collision_honey = ctx.honey ? 1u : 0u;
    sim->world.collision_shimmer = ctx.shimmer ? 1u : 0u;
    if (ctx.honey)
        it->honey_wet = 1;
    if (ctx.shimmer)
        it->shimmer_wet = 1;
    if (wet_now) {
        if (!it->wet) {
            /* Item.cs 49697-49766. NewDust culls off-screen and returns
             * 6000; the dummy-slot writes still land in collections. */
            if (it->wet_count == 0) {
                it->wet_count = 20;
                rc = splash_enter_or_leave(sim, it, lava, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            it->wet = 1;
        }
    } else if (it->wet) {
        it->wet = 0;
        if (it->wet_count == 0) {
            it->wet_count = 20;
            rc = splash_enter_or_leave(sim, it, lava, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (!it->wet) {
        it->lava_wet = 0;
        it->honey_wet = 0;
        it->shimmer_wet = 0;
    }
    if (it->wet_count > 0)
        it->wet_count = (uint8_t)(it->wet_count - 1u);
    return TR_TICK_OK;
}

int tr_item_liquids_clip(tr_tick_sim_t *sim, tr_tick_item_t *it,
                         tr_tick_vec2_t *wet_velocity)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t clipped;

    REQ(sim && it && wet_velocity, "item liquid clip missing args");
    REQ(sim->ck && sim->ck->world_owned && sim->ck->world.tile_type,
        "tick world tiles missing");
    /* Item.cs 49848-49861 */
    init_collision_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    vel.x = it->velocity.x;
    vel.y = it->velocity.y;
    if (it->wet) {
        tr_vec2_t before = vel;
        clipped = tr_collision_tile_collision(&ctx, pos, vel, it->width, it->height,
                                              0, 0, 1);
        if (clipped.x != before.x)
            wet_velocity->x = clipped.x;
        if (clipped.y != before.y)
            wet_velocity->y = clipped.y;
        it->velocity.x = clipped.x;
        it->velocity.y = clipped.y;
    } else {
        clipped = tr_collision_tile_collision(&ctx, pos, vel, it->width, it->height,
                                              0, 0, 1);
        it->velocity.x = clipped.x;
        it->velocity.y = clipped.y;
    }
    /* Collision.TileCollision writes the Collision.up/down statics
     * (Collision.cs:1595-1596). */
    sim->world.collision_up = ctx.up ? 1u : 0u;
    sim->world.collision_down = ctx.down ? 1u : 0u;
    return TR_TICK_OK;
}

int tr_item_check_lava_death(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it;

    REQ(sim, "item lava death missing sim");
    REQ(i >= 0 && i < TR_TICK_CS_MAX_ITEMS, "item slot out of range");
    it = &sim->items[i];
    /* Item.cs 49552-49614. NetMessage is culled at netMode 0. */
    if (it->type == 267) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.CheckLavaDeath type 267 Item.cs:49554");
    }
    if (it->player_index_the_item_is_reserved_for == sim->world.my_player
        && it->rare == 0 && it->type >= 0
        && !tr_item_sets_is_lava_immune_regardless_of_rarity(it->type)) {
        it->active = 0;
        it->type = 0;
        it->stack = 0;
    }
    return TR_TICK_OK;
}

int tr_item_shimmering(tr_tick_sim_t *sim, int32_t i)
{
    (void)i;
    /* Item.cs 48972-48998 and GetShimmered 49017. No fixture reaches this
     * arm; keep fail-closed rather than a silent no-op. */
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Item.Shimmering Item.cs:49419");
}
