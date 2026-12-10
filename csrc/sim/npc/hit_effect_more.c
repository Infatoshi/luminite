/* VanillaHitEffect arms for the NPC types the probe-3 fight set reaches
 * (True Excalibur on each NPC; npc-combat lane). Oracle: NPC.cs
 * VanillaHitEffect 66064-73293. Each arm cites its NPC.cs lines; an arm
 * that ends in "return;" in C# returns here too, and types with no arm at
 * all only take the shared prefix (party hat, daybreak) in combat.c.
 * Dust.NewDust screen-culls before RNG (Dust.cs 161-165); Gore.NewGore
 * draws Main.rand for its velocity.
 */

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_sim.h"

#include <math.h>

typedef struct {
    tr_tick_sim_t *sim;
    tr_tick_npc_t *npc;
    int rc;
} hx_t;

/* Dust.NewDust(pos, w, h, type, sx, sy, alpha, color, scale). */
static int32_t dn(hx_t *h, float x, float y, int32_t w, int32_t hh, int32_t type, float sx,
                  float sy, int32_t alpha, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                  float scale)
{
    int32_t ds = 6000;

    if (h->rc == TR_TICK_OK)
        h->rc = tr_npc_dust_new(h->sim, x, y, w, hh, type, sx, sy, alpha, r, g, b, a, scale,
                                &ds);
    return ds;
}

/* Dust.NewDust(position, width, height, type, sx, sy, alpha, color, scale). */
static int32_t dp(hx_t *h, int32_t type, float sx, float sy, int32_t alpha, uint8_t r,
                  uint8_t g, uint8_t b, uint8_t a, float scale)
{
    return dn(h, h->npc->position.x, h->npc->position.y, h->npc->width, h->npc->height, type,
              sx, sy, alpha, r, g, b, a, scale);
}

/* Dust.NewDust(position, width, height, type, sx, sy) with defaults. */
static int32_t d0(hx_t *h, int32_t type, float sx, float sy)
{
    return dp(h, type, sx, sy, 0, 0, 0, 0, 0, 1.0f);
}

static void dmul(hx_t *h, int32_t ds, float m)
{
    if (h->rc == TR_TICK_OK)
        h->rc = tr_npc_dust_scale_velocity(h->sim, ds, m, m);
}

static void dnograv(hx_t *h, int32_t ds)
{
    if (h->rc == TR_TICK_OK)
        h->rc = tr_npc_dust_set_bool(h->sim, ds, "noGravity", 1);
}

static void dbool(hx_t *h, int32_t ds, const char *name)
{
    if (h->rc == TR_TICK_OK)
        h->rc = tr_npc_dust_set_bool(h->sim, ds, name, 1);
}

static void df32(hx_t *h, int32_t ds, const char *name, float v)
{
    if (h->rc == TR_TICK_OK)
        h->rc = tr_npc_dust_set_f32(h->sim, ds, name, v);
}

/* Gore.NewGore(pos, vel, type, scale); returns the slot. */
static int32_t gn(hx_t *h, float x, float y, float vx, float vy, int32_t type, float scale)
{
    int32_t gs = 600;

    if (h->rc == TR_TICK_OK)
        h->rc = tr_npc_gore_new_slot(h->sim, x, y, vx, vy, type, scale, &gs);
    return gs;
}

/* Gore.NewGore(position + (dx, dy), velocity, type, scale). */
static void gv(hx_t *h, float dx, float dy, int32_t type, float scale)
{
    gn(h, h->npc->position.x + dx, h->npc->position.y + dy, h->npc->velocity.x,
       h->npc->velocity.y, type, scale);
}

static void gmul(hx_t *h, int32_t gs, float m)
{
    float x = 0.0f, y = 0.0f;

    if (h->rc == TR_TICK_OK)
        h->rc = tr_npc_gore_get_vec2(h->sim, gs, "velocity", &x, &y);
    if (h->rc == TR_TICK_OK)
        h->rc = tr_npc_gore_set_vec2(h->sim, gs, "velocity", x * m, y * m);
}

static int live(const hx_t *h, int32_t i, double dmg, double mul)
{
    return (double)i < dmg / (double)h->npc->life_max * mul;
}

/* The skeleton arm. NPC.cs 72035-72143. */
static void skeleton_gores(hx_t *h, int32_t t, float s)
{
    int32_t head = 42, mid = 43, legs = 44;

    if (t == 201 || t == 450) {
        gv(h, 0, 0, 265, s);
        gv(h, 0, 0, 267, s);
    } else if (t == 202 || t == 451) {
        gv(h, 0, 0, 268, s);
    } else if (t == 203 || t == 452) {
        gv(h, 0, 0, 269, s);
        legs = 266;
    } else {
        gv(h, 0, 0, head, s);
        if (t == 77)
            gv(h, 0, 0, 106, s);
        if (t == 110)
            gv(h, 0, 0, 130, s);
        gv(h, 0, 20, mid, s);
        gv(h, 0, 20, mid, s);
        if (t == 110)
            gv(h, 0, 34, 131, s);
        gv(h, 0, 34, legs, s);
        gv(h, 0, 34, legs, s);
        return;
    }
    gv(h, 0, 20, mid, s);
    gv(h, 0, 20, mid, s);
    gv(h, 0, 34, legs, s);
    gv(h, 0, 34, legs, s);
}

int tr_npc_hit_effect_more(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hd, double dmg,
                           int *handled)
{
    hx_t hh = { sim, npc, TR_TICK_OK };
    hx_t *h = &hh;
    int32_t t = npc->type, i, ds;
    float s = npc->scale;
    int alive = npc->life > 0;

    *handled = 1;
    switch (t) {
    case 68: case 172: case 380: case 595: case 596: case 597: case 598: case 599:
    case 600: case 664:
        /* No VanillaHitEffect arm (NPC.cs 66064-73293). */
        return TR_TICK_OK;
    case 81: case 121: {
        /* Corrupt Slime / Slimer. NPC.cs 69314-69353. */
        if (alive) {
            for (i = 0; live(h, i, dmg, 100.0); i++)
                dp(h, 14, 0.0f, 0.0f, npc->alpha, npc->color.r, npc->color.g, npc->color.b,
                   npc->color.a, 1.0f);
            return h->rc;
        }
        for (i = 0; i < 50; i++) {
            ds = dp(h, 14, (float)hd, 0.0f, npc->alpha, npc->color.r, npc->color.g,
                    npc->color.b, npc->color.a, 1.0f);
            dmul(h, ds, 2.0f);
        }
        if (h->rc != TR_TICK_OK || sim->world.net_mode == 1)
            return h->rc;
        if (t == 121) {
            int32_t slot = -1;

            h->rc = tr_npc_new(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)),
                               (int32_t)(npc->position.y + (float)npc->height), 81, 0, 0.0f,
                               0.0f, 0.0f, 0.0f, 255, &slot);
            if (h->rc == TR_TICK_OK && slot >= 0 && slot < 200 && slot < TR_TICK_SIM_NPC_CAP) {
                h->rc = tr_npc_set_defaults_keep_place(sim, &sim->npcs[slot], -2);
                if (h->rc == TR_TICK_OK) {
                    sim->npcs[slot].velocity.x = npc->velocity.x;
                    sim->npcs[slot].velocity.y = npc->velocity.y;
                }
            }
            /* Main.npc[200] when NewNPC finds no slot: SetDefaults on the
             * dummy is unbound here. */
            if (h->rc == TR_TICK_OK && !(slot >= 0 && slot < 200))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HitEffect 121 full npc array NPC.cs 69328");
            gv(h, 0.0f, 0.0f, 94, s);
            return h->rc;
        }
        if (s >= 1.0f) {
            int32_t num410 = tr_rng_next_max(&sim->main_rand, 2, 69337u) + 2, k;

            for (k = 0; k < num410 && h->rc == TR_TICK_OK; k++) {
                int32_t slot = -1;
                tr_tick_npc_t *c;

                h->rc = tr_npc_new(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)),
                                   (int32_t)(npc->position.y + (float)npc->height), 1, 0, 0.0f,
                                   0.0f, 0.0f, 0.0f, 255, &slot);
                if (h->rc != TR_TICK_OK)
                    break;
                if (!(slot >= 0 && slot < 200 && slot < TR_TICK_SIM_NPC_CAP))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented HitEffect 81 full npc array NPC.cs 69340");
                h->rc = tr_npc_set_defaults_keep_place(sim, &sim->npcs[slot], -1);
                if (h->rc != TR_TICK_OK)
                    break;
                c = &sim->npcs[slot];
                c->velocity.x = npc->velocity.x * 3.0f;
                c->velocity.y = npc->velocity.y;
                c->velocity.x += (float)tr_rng_next_range(&sim->main_rand, -10, 10, 69344u) * 0.1f
                    + (float)(k * npc->direction) * 0.3f;
                c->velocity.y -= (float)tr_rng_next_range(&sim->main_rand, 0, 10, 69345u) * 0.1f
                    + (float)k;
                c->ai[1] = (float)k;
            }
        }
        return h->rc;
    }
    case 386:
        /* NPC.cs 68463-68477. The living loop divides by (lifeMax * 50). */
        if (alive) {
            for (i = 0; (double)i < dmg / (double)(npc->life_max * 50); i++)
                d0(h, 227, (float)hd, -1.0f);
            return h->rc;
        }
        for (i = 0; i < 30; i++)
            d0(h, 227, 2.5f * (float)hd, -2.5f);
        gv(h, 0.0f, 0.0f, 600, s);
        gv(h, 0.0f, 20.0f, 601, s);
        gv(h, 0.0f, 34.0f, 602, s);
        return h->rc;
    case 63: {
        /* NPC.cs 69404-69421 (63 / 64 / 103 jellyfish colours). */
        uint8_t r = 50, g = 120, b = 255;

        for (i = 0; alive ? live(h, i, dmg, 50.0) : i < 25; i++)
            dp(h, 4, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f, 0, r, g, b, 100,
               1.0f);
        return h->rc;
    }
    case 78: case 79: case 80: case 630:
        /* Mummies. NPC.cs 72416-72443. */
        for (i = 0; alive ? live(h, i, dmg, 50.0) : i < 20; i++) {
            ds = dp(h, 31, 0, 0, 0, 0, 0, 0, 0, 1.5f);
            dmul(h, ds, 2.0f);
            dnograv(h, ds);
        }
        if (alive)
            return h->rc;
        {
            static const float k_dy[3] = { -10.0f, 0.0f, 0.0f };
            static const int32_t k_g[3] = { 61, 62, 63 };
            int32_t k;

            for (k = 0; k < 3; k++) {
                float y = k == 0 ? npc->position.y + k_dy[0]
                    : k == 1 ? npc->position.y + (float)(npc->height / 2) - 10.0f
                    : npc->position.y + (float)npc->height - 10.0f;
                int32_t gs = gn(h, npc->position.x, y, (float)hd, 0.0f, k_g[k], s);

                gmul(h, gs, 0.3f);
            }
        }
        return h->rc;
    case 83: case 84: case 179:
        /* Cursed Hammer / Enchanted Sword / Crimson Axe. NPC.cs 70747-70772. */
        if (alive) {
            for (i = 0; live(h, i, dmg, 50.0); i++) {
                ds = dp(h, 31, 0, 0, 0, 0, 0, 0, 0, 1.5f);
                dnograv(h, ds);
            }
            return h->rc;
        }
        for (i = 0; i < 20; i++) {
            ds = dp(h, 31, 0, 0, 0, 0, 0, 0, 0, 1.5f);
            dmul(h, ds, 2.0f);
            dnograv(h, ds);
        }
        for (i = 0; i < 3; i++) {
            float vx = (float)tr_rng_next_range(&sim->main_rand, -2, 3, 70759u);
            float vy = (float)tr_rng_next_range(&sim->main_rand, -2, 3, 70759u);
            int32_t gs = gn(h, npc->position.x,
                            npc->position.y + (float)(npc->height / 2) - 10.0f, vx, vy, 61, s);

            gmul(h, gs, 0.5f);
        }
        return h->rc;
    case 94:
        /* Corruptor. NPC.cs 71082-71099 (the 6 / 94 / 166 arm). */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            dp(h, 18, (float)hd, alive ? -1.0f : -2.0f, npc->alpha, npc->color.r, npc->color.g,
               npc->color.b, npc->color.a, s);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 108, s);
        gv(h, 0, 0, 108, s);
        gv(h, 0, 0, 109, s);
        gv(h, 0, 0, 110, s);
        return h->rc;
    case 112:
        /* Vile Spit. NPC.cs 69284-69296: every hit. */
        for (i = 0; i < 20; i++) {
            ds = dn(h, npc->position.x, npc->position.y + 2.0f, npc->width, npc->height, 18, 0, 0,
                    100, 0, 0, 0, 0, 2.0f);
            if (tr_rng_next_max(&sim->main_rand, 2, 69287u) == 0) {
                if (h->rc == TR_TICK_OK)
                    h->rc = tr_npc_dust_scale_mul(sim, ds, 0.6f);
            } else {
                dmul(h, ds, 1.4f);
                dnograv(h, ds);
            }
        }
        return h->rc;
    case 133:
        /* Wandering Eye. NPC.cs 70202-70220. */
        if (alive) {
            for (i = 0; live(h, i, dmg, 100.0); i++)
                d0(h, 5, (float)hd, -1.0f);
            if ((float)npc->life < (float)npc->life_max * 0.5f && npc->local_ai[0] == 0.0f) {
                npc->local_ai[0] = 1.0f;
                gv(h, 0, 0, 1, 1.0f);
            }
            return h->rc;
        }
        for (i = 0; i < 50; i++)
            d0(h, 5, (float)(2 * hd), -2.0f);
        gv(h, 0, 0, 155, 1.0f);
        gv(h, 0, 14, 155, 1.0f);
        return h->rc;
    case 140:
        /* Possessed Armor. NPC.cs 72571-72589: death only. */
        if (alive)
            return TR_TICK_OK;
        for (i = 0; i < 20; i++) {
            ds = dp(h, 54, 0, 0, 50, 0, 0, 0, 0, 1.5f);
            dmul(h, ds, 2.0f);
            dnograv(h, ds);
        }
        {
            float ys[3];
            int32_t k;

            ys[0] = npc->position.y - 10.0f;
            ys[1] = npc->position.y + (float)(npc->height / 2) - 15.0f;
            ys[2] = npc->position.y + (float)npc->height - 20.0f;
            for (k = 0; k < 3; k++)
                gmul(h, gn(h, npc->position.x, ys[k], (float)hd, 0.0f, 99, s), 0.3f);
        }
        return h->rc;
    case 141:
        /* Toxic Sludge. NPC.cs 69271-69281. */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            dp(h, 4, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f, npc->alpha, 210,
               230, 140, 255, 1.0f);
        return h->rc;
    case 152:
        /* Giant Bat family arm. NPC.cs 69594-69630 (152 gores 175 / 176 / 176). */
        for (i = 0; alive ? live(h, i, dmg, 30.0) : i < 15; i++)
            d0(h, 5, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 175, 1.0f);
        gv(h, 0, 0, 176, 1.0f);
        gv(h, 0, 0, 176, 1.0f);
        return h->rc;
    case 154:
        /* Ice Bat. NPC.cs 69216-69234. */
        for (i = 0; alive ? live(h, i, dmg, 50.0) : i < 50; i++) {
            ds = dp(h, 67, npc->velocity.x, npc->velocity.y, 90, 0, 0, 0, 0, 1.5f);
            dnograv(h, ds);
            dmul(h, ds, 0.2f);
        }
        if (!alive)
            gv(h, 0, 0, 180, s);
        return h->rc;
    case 157:
        /* Angler Fish. NPC.cs 70186-70200. */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            d0(h, 5, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 186, 1.0f);
        gv(h, 14, 0, 187, 1.0f);
        return h->rc;
    case 183:
        /* Ichor Sticker. NPC.cs 69299-69311. */
        if (alive) {
            for (i = 0; live(h, i, dmg, 100.0); i++)
                dp(h, 136, 0, 0, npc->alpha, npc->color.r, npc->color.g, npc->color.b,
                   npc->color.a, 1.0f);
            return h->rc;
        }
        for (i = 0; i < 50; i++) {
            ds = dp(h, 136, (float)hd, 0, npc->alpha, npc->color.r, npc->color.g, npc->color.b,
                    npc->color.a, 1.0f);
            dmul(h, ds, 2.0f);
        }
        return h->rc;
    case 198:
        /* Lihzahrd (198 / 199). NPC.cs 70460-70478. */
        for (i = 0; alive ? live(h, i, dmg, 150.0) : i < 75; i++)
            d0(h, 5, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 258, s);
        gv(h, 0, 20, 259, s);
        gv(h, 0, 20, 259, s);
        gv(h, 0, 20, 260, s);
        gv(h, 0, 20, 260, s);
        gv(h, 0, 20, 261, s);
        return h->rc;
    case 219: case 222:
        /* Arms 217-219 (NPC.cs 71035-71060) and 222 (71062-71080). */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            dp(h, 18, (float)hd, alive ? -1.0f : -2.0f, npc->alpha, npc->color.r, npc->color.g,
               npc->color.b, npc->color.a, s);
        if (alive)
            return h->rc;
        if (t == 219) {
            gv(h, 0, 0, 294, s);
        } else {
            gv(h, 0, -35, 303, s);
            gv(h, 0, -45, 304, s);
            gv(h, 0, 0, 305, s);
            gv(h, 0, 20, 306, s);
            gv(h, 0, 10, 307, s);
            gv(h, 0, -10, 308, s);
        }
        return h->rc;
    case 241: case 242:
        /* NPC.cs 71390-71423. */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            d0(h, 5, alive ? (float)hd : 2.5f * (float)hd, alive ? -1.0f : -2.5f);
        if (alive)
            return h->rc;
        if (t == 241) {
            gv(h, 0, 0, 354, 1.0f);
            gv(h, 0, 0, 355, 1.0f);
        } else {
            gv(h, 0, 0, 356, 1.0f);
            gv(h, 0, 0, 357, 1.0f);
            gv(h, 0, 0, 357, 1.0f);
            gv(h, 0, 0, 358, 1.0f);
            gv(h, 0, 0, 358, 1.0f);
        }
        return h->rc;
    case 269: case 270: case 271: case 272: case 273: case 274: case 275: case 276:
    case 281: case 282: case 283: case 284: case 285: case 286:
        /* Armored bones / Rusty / Blue / Hell armored. NPC.cs 72166-72197. */
        for (i = 0; alive ? live(h, i, dmg, 50.0) : i < 20; i++)
            d0(h, 26, alive ? (float)hd : 2.5f * (float)hd, alive ? -1.0f : -2.5f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 42, s);
        gv(h, 0, 20, 43, s);
        gv(h, 0, 20, 43, s);
        gv(h, 0, 34, 44, s);
        gv(h, 0, 34, 44, s);
        if (t == 269)
            gv(h, 0, 20, 406, s);
        if (t == 270)
            gv(h, 0, 20, 407, s);
        if (t == 271 || t == 272)
            gv(h, 0, 20, 408, s);
        if (t == 274)
            gv(h, 0, 20, 409, s);
        if (t == 276)
            gv(h, 0, 20, 410, s);
        return h->rc;
    case 277: case 278: case 279: case 280:
        /* Hell Armored Bones etc. NPC.cs 72199-72216. */
        if (alive) {
            for (i = 0; live(h, i, dmg, 100.0); i++) {
                ds = d0(h, 174, (float)hd, -1.0f);
                df32(h, ds, "scale", 1.1f);
                dnograv(h, ds);
            }
            return h->rc;
        }
        for (i = 0; i < 75; i++) {
            ds = d0(h, 174, 1.5f * (float)hd, -0.5f);
            dmul(h, ds, 2.0f);
            df32(h, ds, "scale", 1.4f);
            dnograv(h, ds);
        }
        return h->rc;
    case 288:
        /* Dungeon Spirit. NPC.cs 68954-68961: death only. */
        if (alive)
            return TR_TICK_OK;
        for (i = 0; i < 50; i++) {
            ds = d0(h, 180, npc->velocity.x, npc->velocity.y);
            dmul(h, ds, 2.0f);
            dnograv(h, ds);
            df32(h, ds, "scale", 1.4f);
        }
        return h->rc;
    case 289:
        /* Dungeon wisp. NPC.cs 72634-72652. */
        for (i = 0; alive ? live(h, i, dmg, 30.0) : i < 50; i++) {
            ds = dp(h, 181, (0.0f - npc->velocity.x) * 0.2f, (0.0f - npc->velocity.y) * 0.2f, 100,
                    0, 0, 0, 0, 1.8f);
            dbool(h, ds, "noLight");
            dnograv(h, ds);
            dmul(h, ds, 1.3f);
        }
        return h->rc;
    case 290:
        /* Skeleton Sniper. NPC.cs 72370-72388: death only. */
        if (alive)
            return TR_TICK_OK;
        for (i = 0; i < 10; i++) {
            ds = dp(h, 16, 0, 0, 0, 0, 0, 0, 0, 1.5f);
            dmul(h, ds, 2.0f);
            dnograv(h, ds);
        }
        for (i = 0; i < 3; i++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 11, 14, 72379u);

            gmul(h, gn(h, npc->position.x, npc->position.y + 20.0f * (float)i, 0.0f, 0.0f, gt, s),
                 0.5f);
        }
        return h->rc;
    case 287: case 291: case 292: case 293: case 449: case 450: case 451: case 452:
        /* Skeleton arm. NPC.cs 72045-72154 (Bone Lee 287 uses default gores 42/43/44). */
        for (i = 0; alive ? live(h, i, dmg, 50.0) : i < 20; i++)
            d0(h, 26, alive ? (float)hd : 2.5f * (float)hd, alive ? -1.0f : -2.5f);
        if (alive)
            return h->rc;
        skeleton_gores(h, t, s);
        return h->rc;
    case 304:
        /* Hoppin' Jack. NPC.cs 68879-68889. */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 60; i++)
            dp(h, 189, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f, 0, 0, 0, 0, 0,
               1.3f);
        return h->rc;
    case 333: case 334: case 335: case 336: {
        /* Present slimes. NPC.cs 68702-68725. */
        uint8_t r = t == 333 ? 73 : t == 334 ? 24 : t == 335 ? 194 : 228;
        uint8_t g = t == 333 ? 147 : t == 334 ? 146 : t == 335 ? 46 : 200;
        uint8_t b = t == 333 ? 221 : t == 334 ? 79 : t == 335 ? 50 : 1;

        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            dp(h, 4, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f, 150, r, g, b,
               200, 1.0f);
        return h->rc;
    }
    case 374: case 375:
        /* Fungi bulb / Giant fungi bulb. NPC.cs 69154-69160: every hit. */
        for (i = 0; i < 6; i++) {
            ds = dp(h, 165, 0, 0, 50, 0, 0, 0, 0, 1.5f);
            dmul(h, ds, 2.0f);
            dnograv(h, ds);
        }
        return h->rc;
    case 381: case 382: case 385: case 390: case 391:
        /* Martian infantry. NPC.cs 68383-68414, 68447-68461, 68591-68605:
         * the living loop runs dmg / (lifeMax * 50) times. */
        if (alive) {
            for (i = 0; (double)i < dmg / (double)(npc->life_max * 50); i++)
                d0(h, 227, (float)hd, -1.0f);
            return h->rc;
        }
        for (i = 0; i < 30; i++)
            d0(h, 227, 2.5f * (float)hd, -2.5f);
        if (t == 381) {
            gv(h, 0, 0, 587, s);
            gv(h, 0, 0, 590, s);
            gv(h, 0, 20, 588, s);
            gv(h, 0, 34, 589, s);
        } else if (t == 382 || t == 390) {
            gv(h, 0, 0, 591, s);
            gv(h, 0, 20, 592, s);
            gv(h, 0, 34, 593, s);
        } else if (t == 385) {
            gv(h, 0, 0, 597, s);
            gv(h, 0, 20, 598, s);
            gv(h, 0, 34, 599, s);
        } else {
            /* position + UnitX * width / 2f (Vector2 / float multiplies by 1 / 2). */
            float x = npc->position.x + 1.0f * (float)npc->width * 0.5f;

            gn(h, x, npc->position.y + 0.0f * (float)npc->width * 0.5f, npc->velocity.x,
               npc->velocity.y, 607, s);
            gn(h, x, npc->position.y + 0.0f * (float)npc->width * 0.5f, npc->velocity.x,
               npc->velocity.y, 608, s);
            gv(h, 0, 20, 609, s);
        }
        return h->rc;
    case 387: case 388: case 399: case 520: {
        /* Tesla Turret 387 (68480-68497), Martian drone 388 (68537-68562),
         * Martian Probe 399 (68564-68588, critters lane: 388's arm with
         * gores 898/899), Martian Walker 520 (68500-68519). */
        float cx = npc->position.x + (float)(npc->width / 2);
        float cy = npc->position.y + (float)(npc->height / 2);

        if (alive) {
            for (i = 0; t == 387 || t == 520 ? live(h, i, dmg, 20.0)
                                             : (double)i < dmg / (double)(npc->life_max * 50);
                 i++) {
                float px = 0.0f, py = 0.0f;

                ds = d0(h, 226, (float)(-1 * hd), -1.0f);
                if (h->rc == TR_TICK_OK)
                    h->rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (h->rc == TR_TICK_OK)
                    h->rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (cx - px) * 0.25f,
                                                 py + (cy - py) * 0.25f);
                df32(h, ds, "scale", 0.5f);
            }
            return h->rc;
        }
        for (i = 0; i < (t == 388 || t == 399 ? 10 : 30); i++) {
            ds = t == 388 || t == 399 ? d0(h, 226, -2.5f * (float)hd, -2.5f)
                          : d0(h, 226, -1.5f * (float)hd, -1.5f);
            df32(h, ds, "scale", 0.5f);
        }
        if (t == 387) {
            gv(h, 0, 0, 603, s);
            gv(h, 0, 20, 603, s);
            gv(h, 0, 34, 604, s);
        } else if (t == 520) {
            gv(h, 0, 0, 851, s);
            gv(h, 0, 0, 852, s);
            gv(h, 0, 80, 848, s);
            gv(h, 0, 80, 849, s);
            gv(h, 0, 80, 850, s);
        } else {
            float vx = npc->velocity.x, vy = npc->velocity.y;

            if (npc->ai[0] == 3.0f) {
                vx = (float)cos((double)npc->rotation);
                vy = (float)sin((double)npc->rotation);
                if (npc->sprite_direction == 1)
                    vx *= -1.0f;
                vx *= 5.0f;
                vy *= 5.0f;
            }
            gn(h, cx - 10.0f, cy - 10.0f, vx, vy, t == 399 ? 898 : 605, s);
            gn(h, cx - 10.0f, cy - 10.0f, vx, vy, t == 399 ? 899 : 606, s);
        }
        return h->rc;
    }
    case 473: case 474: case 475: case 476: {
        /* Biome mimics. NPC.cs 72272-72294. */
        float cx = npc->position.x + (float)(npc->width / 2);
        float cy = npc->position.y + (float)(npc->height / 2);

        for (i = 0; alive ? live(h, i, dmg, 50.0) : i < 20; i++)
            d0(h, 31, 0, 0);
        if (alive)
            return h->rc;
        gmul(h, gn(h, cx, cy, (float)hd, 0.0f, 61, s), 0.3f);
        gmul(h, gn(h, cx, cy, (float)hd, 0.0f, 62, s), 0.3f);
        gmul(h, gn(h, cx, cy, (float)hd, 0.0f, 63, s), 0.3f);
        return h->rc;
    }
    case 477:
        /* Mothron. NPC.cs L68077-L68094. */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            d0(h, 237, alive ? (float)hd : 2.5f * (float)hd, alive ? -1.0f : -2.5f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 687, s);
        gv(h, 0, 0, 688, s);
        gv(h, 0, 0, 689, s);
        gv(h, 0, 0, 690, s);
        gv(h, 0, 0, 691, s);
        return h->rc;
    case 478:
        /* Vampire Miner? NPC.cs 68101-68117. */
        if (alive) {
            for (i = 0; i < 10; i++) {
                ds = d0(h, 238, (float)hd, -1.0f);
                dnograv(h, ds);
            }
            return h->rc;
        }
        for (i = 0; i < 50; i++)
            d0(h, 237 + tr_rng_next_max(&sim->main_rand, 2, 68110u), 2.5f * (float)hd, -2.5f);
        gv(h, 0, 0, 684, s);
        gv(h, 0, 0, 685, s);
        gv(h, 0, 0, 686, s);
        gv(h, 0, 0, 684 + tr_rng_next_max(&sim->main_rand, 3, 68116u), s);
        return h->rc;
    case 479:
        /* NPC.cs 68085-68099. */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            d0(h, 237, alive ? (float)hd : 2.5f * (float)hd, alive ? -1.0f : -2.5f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 681, s);
        gv(h, 0, 0, 682, s);
        gv(h, 0, 0, 683, s);
        return h->rc;
    case 494: case 495: case 496: case 497:
        /* Crawdads 494 / 495 (69543-69558) and Giant Shellies 496 / 497
         * (69560-69574). */
        for (i = 0; alive ? live(h, i, dmg, 30.0) : i < 15; i++)
            d0(h, 5, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        if (alive)
            return h->rc;
        if (t <= 495) {
            gv(h, 0, 0, 736 + (t - 494) * 2, 1.0f);
            gv(h, 0, 0, 735 + (t - 494) * 2, 1.0f);
        } else {
            gv(h, 0, 0, 739 + (t - 496), 1.0f);
        }
        return h->rc;
    case 498: case 499: case 500: case 501: case 502: case 503: case 504: case 505:
    case 506:
        /* Salamanders. NPC.cs 69576-69592. */
        for (i = 0; alive ? live(h, i, dmg, 30.0) : i < 15; i++)
            d0(h, 5, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 750 + (t - 498), 1.0f);
        gv(h, 0, 16, 741 + (t - 498), 1.0f);
        gv(h, 0, 18, 759 + (t - 498), 1.0f);
        return h->rc;
    case 521:
        /* Desert Spirit. NPC.cs 66272-66288. */
        for (i = 0; alive ? live(h, i, dmg, 200.0) : (float)i < 200.0f; i++) {
            ds = dp(h, 228, (float)(6 * hd), npc->velocity.y, 0, 0, 0, 0, 0, 3.0f);
            dnograv(h, ds);
            dmul(h, ds, 5.0f);
        }
        return h->rc;
    case 524: case 525: case 526: case 527: {
        /* Ghouls. NPC.cs 67922-67971. */
        int32_t num204 = t == 525 ? 75 : t == 526 ? 170 : t == 527 ? 67 : 0;
        int32_t num206 = t == 525 ? 867 : t == 526 ? 871 : t == 527 ? 879 : 863;

        for (i = 0; alive ? live(h, i, dmg, 20.0) : i < 20; i++) {
            d0(h, 5, (float)hd, -1.0f);
            if (tr_rng_next_max(&sim->main_rand, alive ? 4 : 3, alive ? 67943u : 67955u) == 0
                && num204 > 0) {
                ds = d0(h, num204, 0, 0);
                dnograv(h, ds);
                df32(h, ds, "scale", 1.5f);
                df32(h, ds, "fadeIn", 1.0f);
                dmul(h, ds, 3.0f);
            }
        }
        if (alive)
            return h->rc;
        gv(h, 0, 0, num206, s);
        gv(h, 0, 0, num206 + 1, s);
        gv(h, 0, 20, num206 + 2, s);
        gv(h, 0, 20, num206 + 2, s);
        gv(h, 0, 34, num206 + 3, s);
        gv(h, 0, 34, num206 + 3, s);
        return h->rc;
    }
    case 528: case 529:
        /* Lamias. NPC.cs 67973-67993. */
        for (i = 0; alive ? live(h, i, dmg, 20.0) : i < 20; i++)
            d0(h, 5, (float)hd, -1.0f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, t == 529 ? 876 : 875, s);
        gv(h, 0, 20, 877, s);
        gv(h, 0, 20, 877, s);
        gv(h, 0, 34, 878, s);
        return h->rc;
    case 530: case 531:
        /* Desert Scorpions. NPC.cs 67995-68011. */
        for (i = 0; alive ? live(h, i, dmg, 30.0) : i < 20; i++)
            dp(h, 250, alive ? (float)hd : 2.5f * (float)hd, alive ? -1.0f : -2.5f, 100, 0, 0, 0,
               0, 1.0f);
        if (alive)
            return h->rc;
        for (i = 883; i <= 887; i++)
            gv(h, 0, 0, i, 1.0f);
        return h->rc;
    case 532:
        /* Dune Splicer? NPC.cs 68013-68028. */
        for (i = 0; alive ? live(h, i, dmg, 50.0) : i < 50; i++)
            dp(h, 5, alive ? (float)hd : 2.5f * (float)hd, alive ? -1.0f : -2.5f, 100, 0, 0, 0, 0,
               1.0f);
        if (alive)
            return h->rc;
        for (i = 888; i <= 891; i++)
            gv(h, 0, 0, i, 1.0f);
        return h->rc;
    case 534:
        /* NPC.cs 70355-70372. */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            d0(h, 5, alive ? (float)hd : 2.5f * (float)hd, alive ? -1.0f : -2.5f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 894, s);
        gv(h, 0, 20, 895, s);
        gv(h, 0, 20, 895, s);
        gv(h, 0, 34, 896, s);
        gv(h, 0, 34, 896, s);
        return h->rc;
    case 537:
        /* NPC.cs 68728-68738. */
        for (i = 0; alive ? live(h, i, dmg, 100.0) : i < 50; i++)
            d0(h, 32, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        return h->rc;
    case 541: {
        /* Sand Elemental. NPC.cs 66867-66909: Color(222, 108, 48) * 0.7f. */
        for (i = 0; alive ? live(h, i, dmg, 200.0) : i < 30; i++) {
            int32_t k;

            for (k = 0; k < 2; k++) {
                ds = d0(h, 268, 0, 0);
                if (h->rc == TR_TICK_OK)
                    h->rc = tr_npc_dust_set_color(sim, ds, "color", 155, 75, 33, 178);
                dnograv(h, ds);
                df32(h, ds, "scale", 1.5f);
                df32(h, ds, "fadeIn", 0.7f);
                dmul(h, ds, 3.0f);
            }
        }
        if (alive)
            return h->rc;
        gv(h, 0, 0, 960, s);
        gv(h, 0, 20, 961, s);
        gv(h, 0, 20, 963, s);
        gv(h, 0, 40, 962, s);
        return h->rc;
    }
    case 542: case 543: case 544: case 545: {
        /* Sand Sharks. NPC.cs 70393-70439. */
        int32_t g = 944 + (t - 542) * 4;
        float vx = npc->velocity.x * 0.8f, vy = npc->velocity.y * 0.8f;

        for (i = 0; alive ? live(h, i, dmg, 150.0) : i < 75; i++)
            d0(h, 5, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        if (alive)
            return h->rc;
        gn(h, npc->position.x, npc->position.y, vx, vy, g, 1.0f);
        gn(h, npc->position.x + 14.0f, npc->position.y, vx, vy, g + 1, 1.0f);
        gn(h, npc->position.x + 14.0f, npc->position.y, vx, vy, g + 2, 1.0f);
        gn(h, npc->position.x + 14.0f, npc->position.y, vx, vy, g + 3, 1.0f);
        return h->rc;
    }
    case 582: {
        /* Dune Splicer? 582. NPC.cs 70222-70275 (num503 30, num504 10). */
        for (i = 0; alive ? (double)i < dmg / (double)npc->life_max * 30.0 : (float)i < 10.0f;
             i++)
            d0(h, 250, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 1102, 1.0f);
        gv(h, 0, 0, 1103, 1.0f);
        return h->rc;
    }
    case 618: {
        /* Dreadnautilus. NPC.cs 66835-66865. */
        for (i = 0; alive ? live(h, i, dmg, 200.0) : (float)i < 200.0f; i++) {
            ds = d0(h, 5, (float)hd, -1.0f);
            dmul(h, ds, 2.5f);
            df32(h, ds, "scale", alive ? 2.0f : 2.5f);
        }
        if (alive)
            return h->rc;
        {
            float rx = npc->position.x + (float)npc->width - 30.0f;

            gn(h, rx, npc->position.y, npc->velocity.x, npc->velocity.y, 1172, s);
            gv(h, 0, 0, 1172, s);
            gn(h, rx, npc->position.y, npc->velocity.x, npc->velocity.y, 1173, s);
            gv(h, 0, 0, 1173, s);
            gv(h, 0, 0, 1174, s);
            gv(h, 0, 0, 1175, s);
            gv(h, 0, 0, 1176, s);
            gv(h, 0, 0, 1176, s);
            gv(h, 0, 0, 1177, s);
            gv(h, 0, 0, 1177, s);
            gv(h, 0, 0, 1178, s);
            gv(h, 0, 0, 1178, s);
        }
        return h->rc;
    }
    case 628:
        /* NPC.cs 69667-69683. */
        for (i = 0; alive ? live(h, i, dmg, 20.0) : i < 10; i++)
            d0(h, 3, alive ? (float)hd : (float)(2 * hd), alive ? -1.0f : -2.0f);
        if (alive)
            return h->rc;
        gv(h, 0, 0, 1205, 1.0f);
        gv(h, 0, 0, 1206, 1.0f);
        gv(h, 0, 0, 1206, 1.0f);
        gv(h, 0, 0, 1207, 1.0f);
        return h->rc;
    default:
        *handled = 0;
        return TR_TICK_OK;
    }
}
