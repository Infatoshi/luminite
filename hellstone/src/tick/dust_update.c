/* Dust.UpdateDust. Dust.cs 406-2016. Off-screen NewDust never activates a
 * slot, so only dust spawned on screen reaches here. Type 43 (reads
 * Lighting.GetColor) and customData arms on an unknown-kind slot fail
 * closed. Lighting.AddLight is presentation; ModDust and ChildSafety
 * (Disabled = true, ChildSafety.cs 22) are no-ops. */

#include "world_update_priv.h"

#include "terraria/tick_checkpoint.h"
#include "terraria/world/dust_update.h"
#include "terraria/collision_tile.h"
#include "terraria/tile_collision.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"

#include <math.h>

enum { TR_DUST_POOL = 6000 };

static tr_ck_value_t *obj_get(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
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

/* Dust.customData is not in the state schema. Spawn sites that set it
 * record its kind here (TR_DUST_CUSTOM_*); a slot seen inactive is reset,
 * as NewDust only reuses inactive slots and nulls customData (Dust.cs 220).
 * Int 0/1 drive the 259/6/158/135 arm; other kinds fail closed in the arms
 * that read customData. */
static uint8_t s_dust_custom[TR_DUST_POOL + 1];

void tr_world_dust_custom_set(int32_t slot, int kind)
{
    if (slot >= 0 && slot <= TR_DUST_POOL)
        s_dust_custom[slot] = (uint8_t)kind;
}

void tr_world_dust_custom_set_obj(tr_tick_sim_t *sim, const tr_ck_value_t *obj, int kind)
{
    tr_ck_value_t *pool = dust_pool(sim);
    if (!pool || pool->kind != TR_CK_KIND_ARRAY || !obj)
        return;
    if (obj >= pool->u.seq.items && obj < pool->u.seq.items + pool->n)
        tr_world_dust_custom_set((int32_t)(obj - pool->u.seq.items), kind);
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
#define CUSTOM(line)                                                             \
    do {                                                                         \
        if (s_dust_custom[i] == TR_DUST_CUSTOM_OTHER)                            \
            DFAIL(line, "customData");                                           \
    } while (0)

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
    float dcount = sim->world.dust_d_count;
    int sand_flag;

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
        tr_ck_value_t *act = obj_get(d, "active");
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
            s_dust_custom[i] = TR_DUST_CUSTOM_NULL;
            continue;
        }
        dcount += 1.0f;
        tv = obj_get(d, "type");
        pv = obj_get(d, "position");
        vv = obj_get(d, "velocity");
        sv = obj_get(d, "scale");
        rv = obj_get(d, "rotation");
        fv = obj_get(d, "fadeIn");
        ng = obj_get(d, "noGravity");
        nl = obj_get(d, "noLight");
        nle = obj_get(d, "noLightEmittence");
        av = obj_get(d, "alpha");
        cv = obj_get(d, "color");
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
        if (type == 309)
            *SC *= 0.97f;
        if ((type >= 86 && type <= 92) || type == 286)
            CUSTOM(524);
        if (type == 240)
            CUSTOM(540);
        if (type == 259 || type == 6 || type == 158 || type == 135) {
            CUSTOM(546);
            if (s_dust_custom[i] == TR_DUST_CUSTOM_INT1) {
                *SC *= 0.98f;
                *VY *= 0.98f;
            }
            if ((s_dust_custom[i] == TR_DUST_CUSTOM_INT0 || s_dust_custom[i] == TR_DUST_CUSTOM_INT1)
                && solid_coll(sim, *PX - 5.0f, *PY - 5.0f, 10, 10) && *FI == 0.0f) {
                *SC *= 0.9f;
                VMUL(0.25f);
            }
        }
        if (type == 263 || type == 264)
            CUSTOM(569);
        if (type == 230) {
            *SC += 0.02f;
            CUSTOM(590);
        }
        if (type == 154 || type == 218) {
            *ROT += *VX * 0.3f;
            *SC -= 0.03f;
        }
        if (type == 182) {
            *ROT += 1.0f;
            CUSTOM(635);
        }
        if (type == 261) {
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
        if (type == 211 && NL && solid_coll(sim, *PX, *PY, 4, 4))
            act->b = 0;
        if (type == 284 && solid_coll(sim, *PX - 4.0f, *PY - 4.0f, 8, 8) && *FI == 0.0f)
            VMUL(0.25f);
        if (type == 213 || type == 260)
            *ROT = 0.0f;
        if (type == 206)
            *SC -= 0.1f;
        if (type == 175)
            *SC -= 0.05f;
        if (type == 174)
            *SC -= 0.01f;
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
            if (type == 229 || type == 228 || type == 279)
                CUSTOM(815);
        } else if (type == 306) {
            if (!NG)
                *VY += 0.05f;
            *SC -= 0.04f;
            if (solid_coll(sim, *PX - 5.0f, *PY - 5.0f, 10, 10) && *FI == 0.0f) {
                *SC *= 0.9f;
                VMUL(0.25f);
            }
        } else if (type == 269) {
            CUSTOM(981);
        } else if (type == 159 || type == 164) {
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
                if (NG) {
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
            /* Lighting.GetColor feeds only AddLight here. */
            *ROT += 0.1f * *SC;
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
        } else if (type == 43) {
            DFAIL(1247, "Lighting.GetColor deactivates");
        } else if (type == 15 || type == 57 || type == 58 || type == 274 || type == 292) {
            *VY *= 0.98f;
            *VX *= 0.98f;
            if (!NLE && NL)
                VMUL(0.95f);
        } else if (type == 204) {
            if (*FI > *SC)
                *SC += 0.02f;
            else
                *SC -= 0.02f;
            VMUL(0.95f);
        } else if ((type >= 110 && type <= 114) || (type >= 311 && type <= 313)) {
            /* Light only. */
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
        } else if (type == 20 || type == 21 || type == 231) {
            *SC += 0.005f;
            *VY *= 0.94f;
            *VX *= 0.94f;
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
            if (NL) {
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
        } else if (type == 55 || type == 56 || type == 73 || type == 74) {
            VMUL(0.98f);
        } else if (type == 71 || type == 72) {
            VMUL(0.98f);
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
        } else if (type == 67 || type == 92 || type == 185 || type == 107) {
            /* Light only. */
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
        }
        if (type == 41) {
            *VX += (float)mr2(sim, -10, 11, 1722u) * 0.01f;
            *VY += (float)mr2(sim, -10, 11, 1723u) * 0.01f;
            if ((double)*VX > 0.75) *VX = 0.75f;
            if ((double)*VX < -0.75) *VX = -0.75f;
            if ((double)*VY > 0.75) *VY = 0.75f;
            if ((double)*VY < -0.75) *VY = -0.75f;
            *SC += 0.007f;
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
            if (NG) {
                VMUL(0.93f);
                if (*FI == 0.0f)
                    *SC += 0.0025f;
            }
            *VX *= 0.97f;
            *VY *= 0.99f;
            *SC -= 0.0025f;
            CUSTOM(1899);
        } else if (type == 226 || type == 272) {
            if (NG) {
                VMUL(0.93f);
                if (*FI == 0.0f)
                    *SC += 0.0025f;
            }
            *VX *= 0.97f;
            *VY *= 0.99f;
            CUSTOM(1918);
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
        if (*PY > sim->world.screen_position.y + (float)sim->world.screen_height)
            act->b = 0;
        /* dCount is a whole number inside the loop, so the 0.5-0.9 steps
         * never fire. Dust.cs 1962-1991. */
        if ((double)dcount == 0.5 || (double)dcount == 0.6 || (double)dcount == 0.7
            || (double)dcount == 0.8 || (double)dcount == 0.9)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.UpdateDust dCount step Dust.cs 1962");
        if (*SC < num113)
            act->b = 0;
        if (!act->b)
            s_dust_custom[i] = TR_DUST_CUSTOM_NULL;
    }
    /* num is never counted, so dCount ends at 0. Dust.cs 2002-2014. */
    sim->world.dust_d_count = 0.0f;
    return TR_TICK_OK;
}
