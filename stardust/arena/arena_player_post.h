/* arena_player_post.h: skip-list replacements inside lifted namespaces
 * that call those lifts' private functions, so they follow the bodies.
 * Single-unit builds include it from arena_player_full.h; -rdc builds from
 * the lift's own unit (TG_RDC_UNIT_<namespace>). */
#if !defined(TG_RDC) || defined(TG_RDC_UNIT_tgl_lava_honey)
/* ---- lava_honey.c splashes ------------------------------------------------ */

namespace tgl_lava_honey {

/* Player.cs:23116 splash loops (lava_honey.c splash_particles): NewDust on
 * the slim pool, then splash_write_slot's writes to the returned slot (the
 * culled dummy's are presentation). Shimmer colors fail closed. */
TG_HD static TG_FN int splash_particles(tg_sim_t *sim, float x, float y, int32_t width, int32_t height,
                                  int32_t type, int loops, float dy, int scale_assign,
                                  float scale_value, int set_alpha, int shimmer,
                                  uint32_t shimmer_site)
{
    int i;
    (void)shimmer_site;
    if (shimmer)
        return TG_UNPORTED(sim, 23097);
    for (i = 0; i < loops; i++) {
        int32_t ds = TG_DUST_DUMMY;
        tg_dust_t *d;
        int rc = tg_dust_new(sim, x, y, width, height, type, 0.0f, 0.0f, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        d = tg_dust_at(sim, ds);
        if (!d)
            continue;
        d->vy -= dy;
        d->vx *= 2.5f;
        if (scale_assign)
            d->scale = scale_value;
        else
            d->scale *= scale_value;
        if (set_alpha)
            d->alpha = 100;
        d->no_gravity = 1;
    }
    return TR_TICK_OK;
}

}

/* ---- player_update_full.c pieces that write the checkpoint tree --------- */

#endif
#if !defined(TG_RDC) || defined(TG_RDC_UNIT_tgl_player_update_full)
namespace tgl_player_update_full {

/* Player.TryBouncingBlocks Player.cs:28661 and TryLandingOnDetonator 28649
 * after UpdateTouchingTiles (player_update_full.c update_touching_and_bounce;
 * TouchedTiles is kept as store_touched_tiles' bouncy flag). */
TG_HD static TG_FN int update_touching_and_bounce(tg_sim_t *sim, tg_player_t *p, int32_t i,
                                            int falling)
{
    int rc;
    rc = tr_tick_player_update_touching_tiles(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->wet && !p->shimmering && (p->velocity.y >= 5.0f || p->velocity.y <= -5.0f)
        && sim->tgs_touched_bouncy)
        return TG_UNPORTED(sim, 28679); /* TryBouncingBlocks bounce */
    (void)falling;
    if (p->who_am_i == sim->world.my_player && p->velocity.y >= 3.0f) {
        int32_t tx = tr_f32_to_i32((p->position.x + (float)p->width * 0.5f) / 16.0f);
        int32_t ty = tr_f32_to_i32((p->position.y + (float)p->height + 0.01f) / 16.0f);
        if (t_active(sim, tx, ty) && t_type(sim, tx, ty) == 411
            && t_frame_y(sim, tx, ty) == 0 && t_frame_x(sim, tx, ty) < 36)
            return TG_UNPORTED(sim, 28654); /* Wiring.HitSwitch */
    }
    return TR_TICK_OK;
}

/* Player.MakeFloorDust Player.cs:19864, walk-dust arm (player_update_full.c
 * make_floor_dust): Dust.NewDust (Player.cs:20006) through arena_dust.h,
 * then the writes to the returned slot. A culled call returns the dummy
 * slot 6000, whose writes are presentation; the draws happen either way. */
TG_HD static TG_FN int make_floor_dust(tg_sim_t *sim, tg_player_t *p, int falling, int32_t type,
                                 int32_t paint_color)
{
    int32_t num2 = falling ? 20 : 1;
    int32_t k;
    if (falling && type == 666)
        return fail_line(sim, "MakeFloorDust 666 falling Player.cs:19896");
    if (type == 666 && paint_color != 0)
        return TG_OK; /* Player.cs:19902-19907: painted poo makes no dust */
    for (k = 0; k < num2; k++) {
        int flag2 = 1;
        int32_t num3 = 76;
        float num5;
        int32_t ds = TG_DUST_DUMMY;
        tg_dust_t dummy;
        tg_dust_t *d;
        int drc;
        if (type == 666)
            return fail_line(sim, "MakeFloorDust 666 paint Player.cs:19903");
        if (type == 53) num3 = 32;
        if (type == 189) num3 = 16;
        if (type == 0) num3 = 0;
        if (type == 123) num3 = 53;
        if (type == 57) num3 = 36;
        if (type == 112) num3 = 14;
        if (type == 234) num3 = 122;
        if (type == 116) num3 = 51;
        if (type == 196) num3 = 108;
        if (type == 193) num3 = 4;
        if (type == 195 || type == 199) num3 = 5;
        if (type == 197) num3 = 4;
        if (type == 229) num3 = 153;
        if (type == 371) num3 = 243;
        if (type == 460) num3 = 108;
        if (type == 25) num3 = 37;
        if (num3 == 32 && tr_rng_next_max(&sim->main_rand, 2, 19957u) == 0)
            flag2 = 0;
        if (num3 == 14 && tr_rng_next_max(&sim->main_rand, 2, 19960u) == 0)
            flag2 = 0;
        if (num3 == 51 && tr_rng_next_max(&sim->main_rand, 2, 19963u) == 0)
            flag2 = 0;
        if (num3 == 36 && tr_rng_next_max(&sim->main_rand, 2, 19966u) == 0)
            flag2 = 0;
        if (num3 == 0 && tr_rng_next_max(&sim->main_rand, 3, 19969u) != 0)
            flag2 = 0;
        if (num3 == 53 && tr_rng_next_max(&sim->main_rand, 3, 19973u) != 0)
            flag2 = 0;
        if (!falling) {
            float num4 = fabsf(p->velocity.x) / 3.0f;
            if ((float)tr_rng_next_max(&sim->main_rand, 100, 19990u) > num4 * 100.0f)
                flag2 = 0;
        }
        if (!flag2)
            continue;
        num5 = p->velocity.x;
        if (num5 > 6.0f)
            num5 = 6.0f;
        if (num5 < -6.0f)
            num5 = -6.0f;
        if (!(p->velocity.x != 0.0f || falling))
            continue;
        drc = tg_dust_new(sim, p->position.x, p->position.y + (float)p->height - 2.0f, p->width, 6,
                          num3, 0.0f, 0.0f, 50, 1.0f, &ds);
        if (drc != TR_TICK_OK)
            return drc;
        d = tg_dust_at(sim, ds);
        if (!d) {
            memset(&dummy, 0, sizeof(dummy));
            d = &dummy;
        }
        if (p->grav_dir == -1.0f)
            d->py -= (float)(p->height + 4);
        if (num3 == 76)
            d->scale += (float)tr_rng_next_max(&sim->main_rand, 3, 20012u) * 0.1f;
        if (num3 == 16 || num3 == 108 || num3 == 153)
            d->scale += (float)tr_rng_next_max(&sim->main_rand, 6, 20017u) * 0.1f;
        if (num3 == 37)
            d->scale += 0.25f;
        if (num3 == 5)
            d->scale += (float)tr_rng_next_range(&sim->main_rand, 2, 8, 20025u) * 0.1f;
        d->no_gravity = 1;
        if (num3 == 322)
            return fail_line(sim, "MakeFloorDust 322 Player.cs:20028");
        if (num2 > 1) {
            d->vx *= 1.2f;
            d->vy *= 0.8f;
            d->vy -= 1.0f;
            d->vx *= 0.8f;
            d->vy *= 0.8f;
            d->scale += (float)tr_rng_next_max(&sim->main_rand, 3, 20043u) * 0.1f;
            d->vx = (d->px - (p->position.x + (float)(p->width / 2))) * 0.2f;
            if (d->vy > 0.0f)
                d->vy *= -1.0f;
            d->vx += num5 * 0.3f;
        } else {
            d->vx *= 0.2f;
            d->vy *= 0.2f;
        }
        d->px -= num5 * 1.0f;
        if (p->grav_dir == -1.0f)
            d->vy *= -1.0f;
    }
    return TR_TICK_OK;
}

/* PlayerMovementAccsCache.CopyFrom / PasteInto PlayerMovementAccsCache.cs:24
 * and 48 (player_update_full.c movement_cache_copy_from / paste_into).
 * canJumpAgain lives in the checkpoint tree (empty here); it is only read
 * back when a mount blocks extra jumps, and no mount is ever active. */
TG_HD static TG_FN int movement_cache_copy_from(tg_sim_t *sim, tg_player_t *p)
{
    tr_tick_player_movement_accs_cache_t *c = &p->movement_abilities_cache;
    (void)sim;
    if (c->ready_to_paste)
        return TR_TICK_OK;
    c->ready_to_paste = 1;
    c->mount_prevented_flight = 1;
    c->mount_prevented_extra_jumps = tr_mount_block_extra_jumps(p) ? 1 : 0;
    c->rocket_time = p->rocket_time;
    c->rocket_delay = p->rocket_delay;
    c->rocket_delay2 = p->rocket_delay2;
    c->wing_time = p->wing_time;
    return TR_TICK_OK;
}

TG_HD static TG_FN int movement_cache_paste_into(tg_sim_t *sim, tg_player_t *p)
{
    tr_tick_player_movement_accs_cache_t *c = &p->movement_abilities_cache;
    if (!c->ready_to_paste)
        return TR_TICK_OK;
    c->ready_to_paste = 0;
    if (c->mount_prevented_flight) {
        p->rocket_time = c->rocket_time;
        p->rocket_delay = c->rocket_delay;
        p->rocket_delay2 = c->rocket_delay2;
        p->wing_time = c->wing_time;
    }
    if (c->mount_prevented_extra_jumps)
        return TG_UNPORTED(sim, 48);
    return TR_TICK_OK;
}

/* Collision.CheckAABBvLineCollision2 (player_update_full.c aabb_line2,
 * verbatim). */
TG_HD static TG_FN int aabb_line2(float px, float py, float w, float h, tr_vec2_t a, tr_vec2_t b)
{
    float minx = px;
    float miny = py;
    float maxx = px + w;
    float maxy = py + h;
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float t0 = 0.0f;
    float t1 = 1.0f;
    float pp[4];
    float qq[4];
    int k;
    pp[0] = -dx; qq[0] = a.x - minx;
    pp[1] = dx;  qq[1] = maxx - a.x;
    pp[2] = -dy; qq[2] = a.y - miny;
    pp[3] = dy;  qq[3] = maxy - a.y;
    for (k = 0; k < 4; k++) {
        if (pp[k] == 0.0f) {
            if (qq[k] < 0.0f)
                return 0;
        } else {
            float r = qq[k] / pp[k];
            if (pp[k] < 0.0f) {
                if (r > t1)
                    return 0;
                if (r > t0)
                    t0 = r;
            } else {
                if (r < t0)
                    return 0;
                if (r < t1)
                    t1 = r;
            }
        }
    }
    return 1;
}

TG_HD static TG_FN int left_slope(int s) { return s == 2 || s == 4; }
TG_HD static TG_FN int right_slope(int s) { return s == 1 || s == 3; }

/* Collision.StepConveyorBelt Collision.cs:2823 for a Player
 * (player_update_full.c step_conveyor_belt). The edge-tile list goes to
 * Collision._cacheForConveyorBelts in the checkpoint tree; the slim keeps
 * its count (world.collision_cache_for_conveyor_belts) and walks the same
 * points. A conveyor push fails closed, as in the port. */
TG_HD static TG_FN int step_conveyor_belt(tg_sim_t *sim, tg_player_t *p)
{
    int32_t num, num2, num3, num4, num5, num6, i, k;
    int32_t n = 0;
    int32_t acc = 0;
    int32_t acc2 = 0;
    int flag = 0;
    int32_t bottom;
    float gd = p->grav_dir;

    if (fabsf(p->gfx_off_y) > 2.0f || p->grap_count > 0 || p->pulley)
        return TR_TICK_OK;
    p->height -= 5;
    p->position.y += 5.0f;
    bottom = tr_f32_to_i32(p->position.y) + p->height;
    num = tr_f32_to_i32(p->position.x);
    num2 = tr_f32_to_i32(p->position.y);
    num3 = tr_f32_to_i32(p->position.x + (float)p->width);
    num4 = tr_f32_to_i32(p->position.y + (float)p->height);
    if (num % 16 == 0)
        num--;
    if (num2 % 16 == 0)
        num2--;
    if (num3 % 16 == 0)
        num3++;
    if (num4 % 16 == 0)
        num4++;
    num5 = num3 / 16 - num / 16;
    num6 = num4 / 16 - num2 / 16;
    num /= 16;
    num2 /= 16;
    for (i = num; i <= num + num5; i++) {
        if (n + 2 > TR_PUF_EDGE_CAP)
            return TG_UNPORTED(sim, 2782);
        n += 2;
    }
    sim->world.collision_cache_for_conveyor_belts = n;
    for (k = 0; k < n; k++) {
        int32_t tx = num + k / 2;
        int32_t ty = (k & 1) ? num2 + num6 : num2;
        int32_t type;
        int32_t dir;
        int32_t num5d;
        int s;
        tr_vec2_t ls, ls2, le, le2;
        float px, py, w, h;
        if (!tr_worldgen_in_world(tx, ty, 0, sim->world.max_tiles_x, sim->world.max_tiles_y)
            || (p->on_track && ty < bottom))
            continue;
        if (!t_active(sim, tx, ty) || !t_nactive(sim, tx, ty))
            continue;
        type = t_type(sim, tx, ty);
        dir = tr_tile_sets_conveyor_direction(type);
        if (dir == 0)
            continue;
        ls.x = ls2.x = (float)(tx * 16);
        le.x = le2.x = (float)(tx * 16 + 16);
        s = t_slope(sim, tx, ty);
        switch (s) {
        case 1:
            ls2.y = (float)(ty * 16);
            le2.y = le.y = ls.y = (float)(ty * 16 + 16);
            break;
        case 2:
            le2.y = (float)(ty * 16);
            ls2.y = le.y = ls.y = (float)(ty * 16 + 16);
            break;
        case 3:
            le.y = ls2.y = le2.y = (float)(ty * 16);
            ls.y = (float)(ty * 16 + 16);
            break;
        case 4:
            ls.y = ls2.y = le2.y = (float)(ty * 16);
            le.y = (float)(ty * 16 + 16);
            break;
        default:
            if (t_half(sim, tx, ty))
                ls2.y = le2.y = (float)(ty * 16 + 8);
            else
                ls2.y = le2.y = (float)(ty * 16);
            ls.y = le.y = (float)(ty * 16 + 16);
            break;
        }
        px = p->position.x - 0.0001f;
        py = p->position.y - 0.0001f;
        w = (float)p->width + 0.0001f * 2.0f;
        h = (float)p->height + 0.0001f * 2.0f;
        num5d = 0;
        if (!tr_tile_sets_platforms(type) && aabb_line2(px, py, w, h, ls, le))
            num5d--;
        if (aabb_line2(px, py, w, h, ls2, le2))
            num5d++;
        if (num5d != 0) {
            flag = 1;
            acc += dir * num5d * (int32_t)gd;
            if (left_slope(s))
                acc2 += (int32_t)gd * -dir;
            if (right_slope(s))
                acc2 -= (int32_t)gd * -dir;
        }
    }
    p->height += 5;
    p->position.y -= 5.0f;
    if (flag && acc != 0)
        return TG_UNPORTED(sim, 2914); /* StepConveyorBelt push */
    (void)acc2;
    return TR_TICK_OK;
}

}
#endif
