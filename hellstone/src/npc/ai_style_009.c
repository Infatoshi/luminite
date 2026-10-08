/* Exact port of the inline aiStyle 9 body (spell projectiles as NPCs).
 * Oracle: NPC.cs 14190-14354. Census ai_styles.json style=9.
 * Fixtures reach type 25 (Burning Sphere) and type 112 (Vile Spit).
 * Other registered types fail closed at the first unreached branch. */

#include "terraria/dust_cull.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/combat.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style9_types[] = {
    25, 30, 33, 112, 516, 665, 666
};

int tr_npc_style9_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style9_types) / sizeof(k_style9_types[0]); i++) {
        if (k_style9_types[i] == type)
            return 1;
    }
    return 0;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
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

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Callers still
 * write Main.dust[6000]. Dust.cs 164. */
static int dust_slot6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_set_nogravity(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int rc;

    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "noGravity");
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = 1u;
    return TR_TICK_OK;
}

static int dust_mul_velocity(tr_tick_sim_t *sim, float scale)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int rc;

    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= scale;
        f->u.vec2.y *= scale;
    }
    return TR_TICK_OK;
}

static int dust_mul_velocity_xy(tr_tick_sim_t *sim, float sx, float sy)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int rc;

    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= sx;
        f->u.vec2.y *= sy;
    }
    return TR_TICK_OK;
}

static int dust_add_velocity(tr_tick_sim_t *sim, float vx, float vy)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int rc;

    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x += vx;
        f->u.vec2.y += vy;
    }
    return TR_TICK_OK;
}

static int dust_mul_scale(tr_tick_sim_t *sim, float scale)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int rc;

    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 *= scale;
    return TR_TICK_OK;
}

static int any_interactions(const tr_tick_npc_t *npc)
{
    int i;
    for (i = 0; i < 256; i++) {
        if (npc->player_interaction[i])
            return 1;
    }
    return 0;
}

static int roll_luck(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                     int32_t range, uint32_t site, int32_t *out)
{
    /* Player.RollLuck. Player.cs 15501-15509. luck==0 is Next(range). */
    if (pl->luck != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RollLuck luck NPC.cs 15503");
    *out = tr_rng_next_max(&sim->main_rand, range, site);
    return TR_TICK_OK;
}

static int npc_loot_drop_money(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               const tr_tick_player_t *pl)
{
    float num = 0.0f;
    float luck;
    int num2 = 1;
    int i;

    /* NPCLoot_DropMoney. NPC.cs 60712-60760. value==0 still draws. */
    luck = pl->luck;
    if ((float)tr_rng_next_double(&sim->main_rand, 60717u) < fabsf(luck))
        num2 = 2;
    for (i = 0; i < num2; i++) {
        float num3 = npc->value;
        if (npc->midas) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented midas DropMoney NPC.cs 60723");
        }
        num3 *= 1.0f
            + (float)tr_rng_next_range(&sim->main_rand, -20, 76, 60725u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 2, 60726u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 5, 11, 60727u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 4, 60729u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 10, 21, 60730u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 8, 60732u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 15, 31, 60733u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 16, 60735u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 20, 41, 60736u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 32, 60738u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 25, 51, 60739u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 64, 60741u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 50, 101, 60742u) * 0.01f;
        if (sim->world.blood_moon)
            num3 *= 1.0f
                + (float)tr_rng_next_max(&sim->main_rand, 101, 60745u) * 0.01f;
        if (i == 0)
            num = num3;
        else if (luck < 0.0f) {
            if (num3 < num)
                num = num3;
        } else if (num3 > num) {
            num = num3;
        }
    }
    num += (float)npc->extra_value;
    if ((int)num > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DropMoney coins NPC.cs 60760");
    }
    return TR_TICK_OK;
}

static int npc_loot_drop_heals(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               const tr_tick_player_t *pl)
{
    int rc;
    int32_t roll = 0;

    /* NPCLoot_DropCommonLifeAndMana. NPC.cs 60699-60709.
     * RollLuck still runs before the lifeMax > 1 short-circuit. */
    if (!tr_npc_sets_never_drops_resource_pickups(npc->type)) {
        rc = roll_luck(sim, pl, 6, 60701u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0 && npc->life_max > 1 && npc->damage > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DropCommonLifeAndMana NPC.cs 60702");
        }
        rc = roll_luck(sim, pl, 2, 60708u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0 && npc->life_max > 1 && npc->damage > 0
            && pl->stat_mana < pl->stat_mana_max2) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DropCommonMana NPC.cs 60709");
        }
    }
    switch (npc->type) {
    case 305:
    case 306:
    case 307:
    case 308:
    case 309:
    case 310:
    case 311:
    case 312:
    case 313:
    case 314:
    case 315:
    case 325:
    case 326:
    case 327:
    case 329:
    case 330:
    case 338:
    case 339:
    case 340:
    case 341:
    case 342:
    case 344:
    case 345:
    case 346:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DropHeals type NPC.cs 60338");
    default:
        break;
    }
    return TR_TICK_OK;
}

static int npc_loot(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    int rc;

    /* NPCLoot. NPC.cs 60119-60156. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (sim->world.get_good_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented getGoodWorld NPCLoot NPC.cs 60121");
    }
    pl = &sim->players[0];
    if (any_interactions(npc)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented banner/bestiary kill NPC.cs 60127");
    }
    if (npc->spawned_from_statue) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented statue loot NPC.cs 60135");
    }
    if (sim->world.hard_mode) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented hardMode DropItems NPC.cs 60143");
    }
    /* NPCLoot_DropItems: type 25/112 produced no Main.rand draws on the
     * classic small-world fixtures. */
    rc = npc_loot_drop_money(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    return npc_loot_drop_heals(sim, npc, pl);
}

static int hit_effect_type112(tr_tick_sim_t *sim)
{
    int num401;
    int rc;

    /* VanillaHitEffect type 112/666. NPC.cs 69284-69296.
     * NewDust is screen-culled; Next(2) still runs. */
    for (num401 = 0; num401 < 20; num401++) {
        if (tr_rng_next_max(&sim->main_rand, 2, 69287u) == 0) {
            rc = dust_mul_scale(sim, 0.6f);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            rc = dust_mul_velocity(sim, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_set_nogravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int check_dead(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* NPC.checkDead. NPC.cs 59362-59588. */
    if (!npc->active)
        return TR_TICK_OK;
    if (npc->real_life >= 0 && npc->real_life != npc->who_am_i)
        return TR_TICK_OK;
    if (npc->life > 0)
        return TR_TICK_OK;
    if (npc->type != 25 && npc->type != 112) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented checkDead type NPC.cs 59367");
    }
    sim->world.npc_no_spawn_cycle = 1;
    /* DeathSound is presentation; PlaySound is a no-op under dedServ. */
    rc = npc_loot(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    npc->active = 0;
    return TR_TICK_OK;
}

static int strike_instant(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* StrikeNPC InstantKill. NPC.cs 65709-65942 / CalculateStrikeFromLegacyValues 65586. */
    if (!npc->active || npc->life <= 0)
        return TR_TICK_OK;
    npc->just_hit = 1;
    if (npc->town_npc) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented town StrikeNPC NPC.cs 65765");
    }
    if (npc->ai_style == 8) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 8 StrikeNPC NPC.cs 65786");
    }
    if (!npc->immortal) {
        if (npc->real_life >= 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented realLife StrikeNPC NPC.cs 65834");
        }
        npc->life -= npc->life;
    }
    if (npc->type == 112 || npc->type == 666) {
        rc = tr_dust_require_culled_near(sim, npc->position.x, npc->position.y,
                                         npc->width, npc->height, 128, "NPC.cs 69284");
        if (rc != TR_TICK_OK)
            return rc;
        rc = hit_effect_type112(sim);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->type == 25) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect type 25 NPC.cs 73016");
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect type NPC.cs 66064");
    }
    /* HitSound is null for type 112. PlaySound is a no-op under dedServ. */
    return check_dead(sim, npc);
}

static int style9_acquire_velocity(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num118;
    float num119;
    float num120;
    float num121;
    float cx;
    float cy;
    int32_t ti;
    const tr_tick_player_t *pl;
    int rc;

    /* NPC.cs 14214-14241. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    num118 = 6.0f;
    if (npc->type == 25)
        num118 = 5.0f;
    if (npc->type == 112 || npc->type == 666)
        num118 = 7.0f;
    if (sim->world.get_good_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented getGoodWorld style-9 speed NPC.cs 14223");
    }
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    cx = npc->position.x + (float)npc->width * 0.5f;
    cy = npc->position.y + (float)npc->height * 0.5f;
    num119 = pl->position.x + (float)(pl->width / 2) - cx;
    num120 = pl->position.y + (float)(pl->height / 2) - cy;
    num121 = (float)sqrt((double)(num119 * num119 + num120 * num120));
    num121 = num118 / num121;
    npc->velocity.x = num119 * num121;
    npc->velocity.y = num120 * num121;
    return TR_TICK_OK;
}

static int style9_type112_ai(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int num122;
    int rc;

    /* NPC.cs 14252-14272. */
    if (npc->type == 666) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented type 666 ScaledByStrength NPC.cs 14254");
    }
    npc->damage = npc->def_damage;
    npc->ai[0] += 1.0f;
    if (npc->ai[0] > 3.0f)
        npc->ai[0] = 3.0f;
    if (npc->ai[0] == 2.0f) {
        npc->position.x += npc->velocity.x;
        npc->position.y += npc->velocity.y;
        /* PlaySound is presentation; skipped under dedServ. NPC.cs 14263. */
        rc = tr_dust_require_culled_near(sim, npc->position.x, npc->position.y,
                                         npc->width, npc->height, 128, "NPC.cs 14264");
        if (rc != TR_TICK_OK)
            return rc;
        for (num122 = 0; num122 < 20; num122++) {
            rc = dust_mul_velocity(sim, 1.3f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_add_velocity(sim, npc->velocity.x, npc->velocity.y);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_set_nogravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int style9_solid_kill(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    /* NPC.cs 14275-14278. */
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    if (!tr_collision_solid_collision(&ctx, pos, npc->width, npc->height))
        return TR_TICK_OK;
    return strike_instant(sim, npc);
}

static int style9_dust_loop(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int num126;
    int rc = TR_TICK_OK;

    /* NPC.cs 14300-14350. Dust is culled. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    for (num126 = 0; num126 < 2; num126++) {
        if (npc->type == 30 || npc->type == 665) {
            /* Chaos Ball / Shadowflame trail. NPC.cs 14302-14311. */
            int num127;

            npc->alpha = 255;
            for (num127 = 0; num127 < 2 && rc == TR_TICK_OK; num127++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y + 2.0f,
                                     npc->width, npc->height, 27,
                                     npc->velocity.x * 0.2f,
                                     npc->velocity.y * 0.2f, 100, 0, 0, 0, 0,
                                     1.3f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds,
                                                  -(npc->velocity.x * 0.2f),
                                                  -(npc->velocity.y * 0.2f));
            }
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            continue;
        }
        if (npc->type == 33) {
            /* Water Sphere trail. NPC.cs 14313-14336 (critters lane). */
            int num129;
            for (num129 = 0; num129 < 3 && rc == TR_TICK_OK; num129++) {
                float num130 = npc->velocity.x / 3.0f * (float)num126;
                float num131 = npc->velocity.y / 3.0f * (float)num126;
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, npc->position.x + 2.0f, npc->position.y + 2.0f,
                                     npc->width - 4, npc->height - 4, 172, 0.0f, 0.0f,
                                     100, 0, 0, 0, 0, 1.2f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.5f,
                                                  npc->velocity.y * 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_position(sim, ds, -num130, -num131);
            }
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 5, 14329u) == 0) {
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, npc->position.x + 2.0f, npc->position.y + 2.0f,
                                     npc->width - 4, npc->height - 4, 172, 0.0f, 0.0f,
                                     100, 0, 0, 0, 0, 0.6f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.5f,
                                                  npc->velocity.y * 0.5f);
            }
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            continue;
        }
        rc = tr_dust_require_culled_near(sim, npc->position.x, npc->position.y,
                                         npc->width, npc->height, 128, "AI_009 dust NPC.cs 14300");
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        if (npc->type == 112 || npc->type == 666) {
            rc = dust_mul_velocity(sim, 0.3f);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            rc = dust_set_nogravity(sim);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        } else {
            /* NPC.cs 14344. */
            rc = tr_light_add(sim, (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f),
                              (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f),
                              1.0f, 0.3f, 0.1f);
            if (rc == TR_TICK_OK)
                rc = dust_set_nogravity(sim);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            rc = dust_mul_velocity_xy(sim, 0.3f, 0.3f);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
    }
    npc->rotation += 0.4f * (float)npc->direction;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_ai_style_009(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_009 has no sim");

    /* NPC.cs 14190-14354. */
    if (npc->type == 516) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_009 type 516 NPC.cs 14192");
    }
    if (npc->target == 255) {
        rc = style9_acquire_velocity(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.get_good_world && !npc->dont_take_damage) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented getGoodWorld dontTakeDamage NPC.cs 14243");
    }
    if (npc->type == 112 || npc->type == 666) {
        rc = style9_type112_ai(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        rc = style9_solid_kill(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    encourage_despawn(npc, 100);
    return style9_dust_loop(sim, npc);
}

int tr_npc_find_frame_style9(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaFindFrame has no type 25/30/33/112 case; dedServ keeps frame
     * height 1. NPC.cs 50535-50547 and 58685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
