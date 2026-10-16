/* Draw-time state writes of the client frame (oracle strip 0125).
 *
 * The 0125 client frame replays, once per tick before the tick's update
 * (LuminiteClientFrame.BeforeTick, full mode only), the writes that
 * Main.DoDraw makes to simulation state, in DoDraw order (Main.cs
 * 53871-53895):
 *   1. DrawNPCs -> DrawNPCDirect: aiStyle 20 spike-ball rotation
 *      (Main.cs 19580-19583).
 *   2. CacheProjDraws (31862-31917) and SortDrawCacheWorms (31997-32001):
 *      the Baby Bird home Center (32003-32023) and the Stardust Dragon
 *      segment re-spacing (32025-32080).
 *   3. DrawProjectiles -> DrawProj: the owner's itemRotation from the yoyo
 *      string (24064-24079) and the chain arms of DrawProj_DrawExtras
 *      (types 262/273/481/271, aiStyle 13, type 190; 24395-25465).
 * Off unless sim->draw_writes_0125. The DrawDust kill rule (Main.cs 53937)
 * that 0125 also replays belongs to the dust owner and is not here. */

#include "terraria/projectile/projectile.h"

#include "terraria/numeric.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>

typedef struct {
    int32_t x, y, w, h;
} dw_rect_t;

static int rect_intersects(dw_rect_t a, dw_rect_t b)
{
    /* Rectangle.Intersects (FNA). */
    return b.x < a.x + a.w && a.x < b.x + b.w && b.y < a.y + a.h && a.y < b.y + b.h;
}

static int32_t get_by_uuid(const tr_tick_sim_t *sim, int32_t owner, int32_t uuid)
{
    /* Projectile.GetByUUID. Projectile.cs 16364-16373. */
    int32_t num;

    if (uuid < 0 || uuid >= 1000 || owner < 0 || owner >= 255)
        return -1;
    {
        /* The sim is the caller's own; the const is this reader's. */
        const int32_t *pid = tr_tick_proj_identity((tr_tick_sim_t *)sim, owner, uuid);
        if (!pid) {
            (void)tr_tick_sim_fail((tr_tick_sim_t *)sim, TR_TICK_ERR_UNIMPLEMENTED,
                                   "UNIMPLEMENTED projectileIdentity owner %d (rows 0 and 255 kept)", owner);
            return -1;
        }
        num = *pid;
    }
    if (num >= 0 && num < TR_TICK_SIM_PROJECTILE_CAP && num < sim->projectile_count
        && sim->projectiles[num].active)
        return num;
    return -1;
}

static float center_x(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float center_y(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static int spike_ball_rotation(tr_tick_sim_t *sim)
{
    /* Main.DrawNPCs (19131-19250) visibility, then DrawNPCDirect 19580-19583. */
    const tr_tick_world_t *g = &sim->world;
    dw_rect_t screen;
    int32_t i;

    screen.x = tr_f32_to_i32(g->screen_position.x) - 800;
    screen.y = tr_f32_to_i32(g->screen_position.y) - 800;
    screen.w = g->screen_width + 1600;
    screen.h = g->screen_height + 1600;
    for (i = 199; i >= 0; i--) {
        tr_tick_npc_t *n;
        dw_rect_t box;
        float cx, cy, dx, dy;

        if (i >= sim->npc_count)
            continue;
        n = &sim->npcs[i];
        if (!n->active || n->type <= 0 || n->hide || n->ai_style != 20)
            continue;
        box.x = tr_f32_to_i32(n->position.x);
        box.y = tr_f32_to_i32(n->position.y);
        box.w = n->width;
        box.h = n->height;
        if (!tr_npc_sets_must_always_draw(n->type) && !rect_intersects(screen, box))
            continue;
        cx = n->position.x + (float)(n->width / 2);
        cy = n->position.y + (float)(n->height / 2);
        dx = n->ai[1] - cx;
        dy = n->ai[2] - cy;
        n->rotation = (float)atan2((double)dy, (double)dx) - 1.57f;
    }
    return TR_TICK_OK;
}

static int baby_birds(tr_tick_sim_t *sim)
{
    /* CacheProjDraws' DrawCacheProjsOverPlayers (types 759 and 908 with
     * localAI[0] > 0, index order), then SortBabyBirdProjectiles walks it
     * from the end (Main.cs 32003-32023). */
    int32_t list[TR_TICK_SIM_PROJECTILE_CAP];
    int32_t n = 0, k, i;

    for (i = 0; i < 1000 && i < sim->projectile_count; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];

        if (!p->active)
            continue;
        if (p->type == 759 || (p->type == 908 && p->local_ai[0] > 0.0f))
            list[n++] = i;
    }
    for (k = n - 1; k >= 0; k--) {
        tr_tick_projectile_t *p = &sim->projectiles[list[k]];
        tr_tick_vec2_t home;
        int rc;

        if (p->type != 759)
            continue;
        if (p->frame != tr_proj_sets_main_proj_frames(759) - 1)
            continue;
        if (p->owner < 0 || p->owner >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "0125 baby bird owner out of range Main.cs 32012");
        rc = tr_projectile_ai158_home_location(sim, &sim->players[p->owner],
                                               tr_f32_to_i32(p->local_ai[0]), &home);
        if (rc != TR_TICK_OK)
            return rc;
        p->position.x = home.x - (float)(p->width / 2);
        p->position.y = home.y - (float)(p->height / 2);
        p->velocity.x = 0.0f;
        p->velocity.y = 0.0f;
    }
    return TR_TICK_OK;
}

static int behind_projectiles_member(tr_tick_sim_t *sim, const tr_tick_projectile_t *p)
{
    /* CacheProjDraws' DrawCacheProjsBehindProjectiles test (31880-31909). */
    int32_t t = p->type;

    if (t == 625 || t == 626 || t == 627 || t == 628 || t == 525 || t == 960 || t == 734
        || t == 946 || (t == 908 && p->local_ai[0] <= 0.0f))
        return 1;
    if (t == 636 || t == 598 || t == 971) {
        if (p->ai[0] == 1.0f) {
            int32_t num = tr_f32_to_i32(p->ai[1]);

            if (num >= 0 && num < 200 && num < sim->npc_count && sim->npcs[num].active
                && sim->npcs[num].type != 492)
                return 0;
        }
        return 1;
    }
    return 0;
}

static int list_remove(int32_t *list, int32_t *n, int32_t v)
{
    /* List<int>.Remove: the first occurrence. */
    int32_t i;

    for (i = 0; i < *n; i++) {
        if (list[i] == v) {
            for (; i + 1 < *n; i++)
                list[i] = list[i + 1];
            (*n)--;
            return 1;
        }
    }
    return 0;
}

static int stardust_dragons(tr_tick_sim_t *sim)
{
    /* SortStardustDragonProjectiles. Main.cs 32025-32080. */
    static int32_t list[TR_TICK_SIM_PROJECTILE_CAP];
    static int32_t out[TR_TICK_SIM_PROJECTILE_CAP];
    int32_t n = 0, nout = 0, i, l;

    for (i = 0; i < 1000 && i < sim->projectile_count; i++) {
        if (sim->projectiles[i].active && behind_projectiles_member(sim, &sim->projectiles[i]))
            list[n++] = i;
    }
    /* The dragon chains go first, each tail-to-head except the head (628)
     * moved last; the rest of the cache follows in its order. */
    for (i = 0; i < n; i++) {
        int32_t num = list[i];
        int32_t chain[TR_TICK_SIM_PROJECTILE_CAP];
        int32_t nc = 0, by, k;

        if (sim->projectiles[num].type != 628)
            continue;
        list_remove(list, &n, num);
        chain[nc++] = num;
        by = get_by_uuid(sim, sim->projectiles[num].owner,
                         tr_f32_to_i32(sim->projectiles[num].ai[0]));
        while (by >= 0) {
            int seen = 0;

            for (k = 0; k < nc; k++)
                if (chain[k] == by)
                    seen = 1;
            if (seen || !sim->projectiles[by].active || sim->projectiles[by].type < 625
                || sim->projectiles[by].type > 627)
                break;
            chain[nc++] = by;
            list_remove(list, &n, by);
            by = get_by_uuid(sim, sim->projectiles[by].owner,
                             tr_f32_to_i32(sim->projectiles[by].ai[0]));
        }
        for (k = nc - 2; k >= 0; k--)
            out[nout++] = chain[k];
        out[nout++] = chain[nc - 1];
        i = -1;
    }
    for (i = 0; i < n; i++)
        out[nout++] = list[i];
    for (l = 0; l < nout; l++) {
        tr_tick_projectile_t *p = &sim->projectiles[out[l]];
        int32_t by2 = get_by_uuid(sim, p->owner, tr_f32_to_i32(p->ai[0]));
        const tr_tick_projectile_t *t;
        float vx, vy, num3, num4, num5, inv;

        if (p->type < 626 || p->type > 628 || by2 < 0
            || !tr_proj_sets_stardust_dragon(sim->projectiles[by2].type))
            continue;
        t = &sim->projectiles[by2];
        vx = center_x(t) - center_x(p);
        vy = center_y(t) - center_y(p);
        if (vx == 0.0f && vy == 0.0f)
            continue;
        num3 = t->scale * 16.0f;
        num4 = (float)sqrt((double)(vx * vx + vy * vy));
        num5 = num3 - num4;
        if (num5 == 0.0f)
            continue;
        /* Vector2.Normalize multiplies by 1 / length. Center setter. */
        inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
        vx *= inv;
        vy *= inv;
        {
            float ncx = center_x(p) + vx * (0.0f - num5);
            float ncy = center_y(p) + vy * (0.0f - num5);

            p->position.x = ncx - (float)(p->width / 2);
            p->position.y = ncy - (float)(p->height / 2);
        }
    }
    return TR_TICK_OK;
}

static int extras_arm_before(const tr_tick_sim_t *sim, const tr_tick_projectile_t *p)
{
    /* The non-writing arms ahead of the itemRotation arms in
     * DrawProj_DrawExtras' else-if chain (Main.cs 24395-25120). */
    int32_t t = p->type;

    if (p->bobber && p->owner >= 0 && p->owner < TR_TICK_SIM_PLAYER_CAP) {
        const tr_tick_player_t *o = &sim->players[p->owner];

        if (o->selected_item >= 0 && o->selected_item < 59
            && o->inventory[o->selected_item].hold_style != 0)
            return 1;
    }
    if (t == 32 || t == 73 || t == 186 || t == 74 || t == 171 || t == 475 || t == 505
        || t == 506 || t == 165 || (t >= 230 && t <= 235) || t == 753 || t == 865 || t == 935
        || t == 256 || t == 322 || t == 315 || t == 331 || t == 332)
        return 1;
    if (t == 372 || t == 383 || t == 396 || t == 403 || t == 404 || t == 446
        || (t >= 486 && t <= 489) || (t >= 646 && t <= 649) || t == 652)
        return 1;
    return p->ai_style == 7;
}

static int writes_item_rotation(const tr_tick_sim_t *sim, const tr_tick_projectile_t *p)
{
    if (p->ai_style == 99 && !p->counterweight)
        return 1;
    if (extras_arm_before(sim, p))
        return 0;
    return p->type == 262 || p->type == 273 || p->type == 481 || p->type == 271
        || p->ai_style == 13 || p->type == 190;
}

static int mounted_center(tr_tick_sim_t *sim, const tr_tick_player_t *o, float *x, float *y)
{
    /* Player.MountedCenter (Player.cs 2303-2307) with HeightOffsetHitboxCenter
     * (2239-2249). Mount.PlayerOffsetHitbox is not ported: fail closed. */
    float off = 0.0f;

    if (o->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented 0125 MountedCenter with a mount Player.cs 2242");
    if (o->portable_stool_info.is_in_use)
        off = (float)(o->portable_stool_info.height_boost
                      - o->portable_stool_info.visual_y_offset);
    *x = o->position.x + (float)(o->width / 2);
    *y = o->position.y + 21.0f + off;
    return TR_TICK_OK;
}

static void chain_item_rotation(tr_tick_projectile_t *p, tr_tick_player_t *o, float mx, float my,
                                float scale)
{
    /* Arms 262/273/481/271 (Main.cs 25121-25150 and its copies, scale 4
     * from Center) and aiStyle 13 (25381-25415, scale 20 from position +
     * (8, 2), vy nudged to 0.0001 when the velocity is zero). */
    float x, y, vx = p->velocity.x, vy = p->velocity.y, n, dx, dy;

    if (scale == 4.0f) {
        x = center_x(p);
        y = center_y(p);
    } else {
        x = p->position.x + 8.0f;
        y = p->position.y + 2.0f;
        if (vx == 0.0f && vy == 0.0f)
            vy = 0.0001f;
    }
    n = (float)sqrt((double)(vx * vx + vy * vy));
    n = scale / n;
    if (p->ai[0] == 0.0f) {
        x -= p->velocity.x * n;
        y -= p->velocity.y * n;
    } else {
        x += p->velocity.x * n;
        y += p->velocity.y * n;
    }
    dx = mx - x;
    dy = my - y;
    if (p->alpha == 0) {
        int32_t s = -1;

        if (p->position.x + (float)(p->width / 2) < mx)
            s = 1;
        o->item_rotation = (float)atan2((double)(dy * (float)s), (double)(dx * (float)s));
    }
}

static int proj_writes(tr_tick_sim_t *sim, tr_tick_projectile_t *p)
{
    /* DrawProjDirect writes for one projectile: the yoyo string, then the
     * DrawExtras chain arms that set the owner's itemRotation. */
    tr_tick_player_t *o;
    float mx = 0.0f, my = 0.0f;
    int rc;

    if (p->owner < 0 || p->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "0125 projectile owner out of range Main.cs 24046");
    o = &sim->players[p->owner];
    rc = mounted_center(sim, o, &mx, &my);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->ai_style == 99 && !p->counterweight) {
        /* DrawProj_DrawYoyoString. Main.cs 24064-24079. */
        float vy0 = my + o->gfx_off_y;
        float num = center_x(p) - mx;
        float num2 = center_y(p) - vy0;
        int32_t num4 = -1;

        if (p->position.x + (float)(p->width / 2) < o->position.x + (float)(o->width / 2))
            num4 = 1;
        num4 *= -1;
        o->item_rotation = (float)atan2((double)(num2 * (float)num4),
                                        (double)(num * (float)num4));
    }
    if (extras_arm_before(sim, p))
        return TR_TICK_OK;
    if (p->type == 262 || p->type == 273 || p->type == 481 || p->type == 271) {
        chain_item_rotation(p, o, mx, my, 4.0f);
    } else if (p->ai_style == 13) {
        chain_item_rotation(p, o, mx, my, 20.0f);
    } else if (p->type == 190) {
        /* Main.cs 25441-25460. */
        float x11 = mx - center_x(p);
        float y10 = my + o->gfx_off_y - center_y(p);

        if (p->alpha == 0) {
            int32_t s = -1;

            if (p->position.x + (float)(p->width / 2) < mx)
                s = 1;
            o->item_rotation = (float)atan2((double)(y10 * (float)s),
                                            (double)(x11 * (float)s));
        }
    }
    return TR_TICK_OK;
}

static int is_held_proj(const tr_tick_sim_t *sim, int32_t i)
{
    /* Some active player's heldProj (oracle strip 0132). */
    int32_t k;

    for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        if (sim->players[k].active && sim->players[k].held_proj == i)
            return 1;
    }
    return 0;
}

static int held_proj_player(tr_tick_sim_t *sim, tr_tick_player_t *pl, int locked)
{
    /* PlayerDrawLayers.DrawHeldProj (3393-3404) reached through
     * DrawPlayer_27_HeldItem (2396) or DrawPlayer_31_ProjectileOverArm
     * (2986): proj.gfxOffY = player.gfxOffY unless
     * HeldProjDoesNotUsePlayerGfxOffY, then DrawProjDirect with no active,
     * hide or screen check. */
    int32_t hp = pl->held_proj;
    tr_tick_projectile_t *p;
    int is_locked = pl->sitting.is_sitting || pl->sleeping.is_sleeping;
    int over_hand, t;

    if (is_locked != locked)
        return TR_TICK_OK;
    if (hp < 0 || pl->ghost)
        return TR_TICK_OK;
    if (pl->invis && pl->item_animation == 0)
        return TR_TICK_OK; /* ShouldNotDraw (Player.cs 2796-2805) */
    if (pl->invis && pl->aggro <= -750)
        return TR_TICK_OK; /* drawn with shadow 1 */
    if (hp >= TR_TICK_SIM_PROJECTILE_CAP || hp >= 1000)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "0132 heldProj %d out of range PlayerDrawLayers.cs 3393", (int)hp);
    p = &sim->projectiles[hp];
    t = p->type;
    over_hand = t == 460 || t == 535 || t == 600;
    if (pl->just_dropped_an_item && !over_hand)
        return TR_TICK_OK;
    if (!(t == 947 || t == 948 || t == 25 || t == 26 || t == 35 || t == 63 || t == 154
          || t == 247 || t == 757 || t == 699))
        p->gfx_off_y = pl->gfx_off_y;
    return proj_writes(sim, p);
}

static int held_proj_pass(tr_tick_sim_t *sim, int locked)
{
    /* Players in DoDraw order (Main.cs 19088-19101): other active players
     * with !outOfRange by slot, then the local player. */
    int32_t k, me = sim->world.my_player;
    int rc;

    for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        tr_tick_player_t *pl = &sim->players[k];

        if (k == me || !pl->active || pl->out_of_range)
            continue;
        rc = held_proj_player(sim, pl, locked);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (me < 0 || me >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    return held_proj_player(sim, &sim->players[me], locked);
}

static int proj_item_rotation(tr_tick_sim_t *sim)
{
    /* Main.DrawProjectiles 19015-19047 -> DrawProj screen check (Camera
     * rectangle grown by DrawScreenCheckFluff; zoom 1 leaves the
     * GameViewMatrix translation at 0). */
    const tr_tick_world_t *g = &sim->world;
    int32_t i;

    for (i = 0; i < 1000 && i < sim->projectile_count; i++) {
        tr_tick_projectile_t *p = &sim->projectiles[i];
        dw_rect_t cam, box;
        int32_t fluff;
        int rc;

        if (!p->active || p->type <= 0)
            continue;
        if (p->hide) {
            if (writes_item_rotation(sim, p) && !(sim->draw_writes_0125 >= 2 && is_held_proj(sim, i)))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented 0125 hidden projectile %d type %d writes itemRotation",
                                        (int)i, (int)p->type);
            continue;
        }
        fluff = tr_proj_sets_draw_screen_check_fluff(p->type);
        cam.x = tr_f32_to_i32(g->screen_position.x) - fluff;
        cam.y = tr_f32_to_i32(g->screen_position.y) - fluff;
        cam.w = g->screen_width + fluff * 2;
        cam.h = g->screen_height + fluff * 2;
        box.x = tr_f32_to_i32(p->position.x);
        box.y = tr_f32_to_i32(p->position.y);
        box.w = p->width;
        box.h = p->height;
        if (!rect_intersects(cam, box))
            continue;
        if (!writes_item_rotation(sim, p))
            continue;
        rc = proj_writes(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_tick_draw_writes(tr_tick_sim_t *sim)
{
    int rc;

    if (!sim || !sim->draw_writes_0125)
        return TR_TICK_OK;
    rc = spike_ball_rotation(sim);
    if (rc != TR_TICK_OK)
        return rc;
    rc = baby_birds(sim);
    if (rc != TR_TICK_OK)
        return rc;
    rc = stardust_dragons(sim);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->draw_writes_0125 >= 2) {
        /* Oracle strip 0132: HeldProjPass(locked) before DrawProjectiles. */
        rc = held_proj_pass(sim, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = proj_item_rotation(sim);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->draw_writes_0125 >= 2)
        return held_proj_pass(sim, 0); /* players drawn after projectiles */
    return TR_TICK_OK;
}
