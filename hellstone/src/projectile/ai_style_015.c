/* Exact port of Projectile.VanillaAI aiStyle 15 (ProjAIStyleID.Flail).
 * Oracle: Projectile.cs 18854-18856 dispatch, AI_015_Flails 30990-31318,
 * AI_015_HandleMovementCollision 30925-30981, AI_015_Flails_Dust 31522-31581.
 * Census ai_styles.json projectile style=15.
 *
 * Supported types: 25 Ball O' Hurt, 26 Blue Moon, 35 Sunfury, 63 Dao of Pow,
 * 154 Flower Pow, 247 Flairon, 757 Solar Eruption, 947/948 Cool Whip.
 * Other flail types fail closed. Dust.NewDust is screen-culled before RNG;
 * Main.rand draws that sit before NewDust still run. SoundEngine is skipped
 * under Main.dedServ. Channeling spin, Solar Eruption spawn, Flairon bubble
 * spawn, and the swing-out tile-impact explosion stay fail-closed until a
 * fixture reaches them.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world/tile_dust.h"
#include "terraria/worldgen_pass_015_support.h"

#include <math.h>
#include <string.h>

static const int32_t k_style15_types[] = {
    25, 26, 35, 63, 154, 247, 757, 947, 948
};

/* (float)Math.PI and (float)(Math.PI * 2.0). MathHelper.cs 45, 60. */
static const float k_pi = 3.14159274f;
static const float k_two_pi = 6.28318548f;

int tr_projectile_style15_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style15_types) / sizeof(k_style15_types[0]); i++) {
        if (k_style15_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-716. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * inv;
    *out_y = y * inv;
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y) ? 1 : 0;
    return 1;
}

static void vec2_safe_normalize(float x, float y, float defx, float defy,
                                float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if (vec2_is_zero(x, y) || vec2_has_nans(x, y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    vec2_normalize(x, y, ox, oy);
}

static void vec2_move_towards(float cx, float cy, float tx, float ty,
                              float max_move, float *ox, float *oy)
{
    /* Utils.MoveTowards. Utils.cs 1022-1029. */
    float dx = tx - cx;
    float dy = ty - cy;
    if (vec2_len(dx, dy) < max_move) {
        *ox = tx;
        *oy = ty;
        return;
    }
    vec2_safe_normalize(dx, dy, 0.0f, 0.0f, &dx, &dy);
    *ox = cx + dx * max_move;
    *oy = cy + dy * max_move;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_two_pi);
    if (angle <= -k_pi)
        return angle + k_two_pi;
    if (angle > k_pi)
        return angle - k_two_pi;
    return angle;
}

static float proj_center_x(const tr_tick_projectile_t *proj)
{
    return proj->position.x + (float)(proj->width / 2);
}

static float proj_center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float mounted_center_x(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter
     * is 0 without a mount or portable stool. */
    return pl->position.x + (float)(pl->width / 2);
}

static float mounted_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + 21.0f;
}

static int player_cced(const tr_tick_player_t *pl)
{
    /* Player.CCed. Player.cs 2321-2327. */
    if (!pl->frozen && !pl->webbed && !pl->custom_c_ced)
        return pl->stoned ? 1 : 0;
    return 1;
}

static void set_proj_center(tr_tick_projectile_t *proj, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-81. */
    proj->position.x = cx - (float)(proj->width / 2);
    proj->position.y = cy - (float)(proj->height / 2);
}

static void change_dir(tr_tick_player_t *pl, int32_t dir)
{
    /* Player.ChangeDir. Player.cs 35069-35101. Pulley arm is fail-closed
     * by the caller if pulley is set. */
    if (dir == pl->direction)
        return;
    pl->direction = dir;
    /* TML 1.4.5 forward-port. Player.cs 35098-35101. 0 * -1 is -0. */
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    pl->item_location.x = mounted_center_x(pl)
        + (mounted_center_x(pl) - pl->item_location.x);
}

static void set_dummy_item_time(tr_tick_player_t *pl, int32_t frames)
{
    /* Player.SetDummyItemTime. Player.cs 3096-3100. */
    pl->item_animation = frames;
    pl->item_time = frames;
    pl->item_time_max = frames + 1;
}

static void reset_local_npc_hit_immunity(tr_tick_projectile_t *proj)
{
    /* Projectile.ResetLocalNPCHitImmunity. Projectile.cs 30983-30988. */
    int i;
    for (i = 0; i < 200; i++)
        proj->local_npc_immunity[i] = 0;
}

static int flails_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       int do_fast_throw_dust)
{
    int rc;
    int32_t ds = 6000;
    float px = proj->position.x, py = proj->position.y;

    /* AI_015_Flails_Dust. Projectile.cs 31522-31581. */
    if (proj->type == 25) {
        int32_t max_value = do_fast_throw_dust ? 1 : 15;

        if (tr_rng_next_max(&sim->main_rand, max_value, 31529u) == 0)
            return tr_npc_dust_new(sim, px, py, proj->width, proj->height, 14, 0.0f, 0.0f,
                                   150, 0, 0, 0, 0, 1.3f, &ds);
        return TR_TICK_OK;
    }
    if (proj->type == 757) {
        /* Projectile.cs 31531-31553. velocity / 4f is * 0.25f. */
        const tr_tick_player_t *op = &sim->players[proj->owner];
        float vlen = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                          + proj->velocity.y * proj->velocity.y));
        int32_t num = vlen < 8.0f ? 10 : 4;
        float f;
        int i;

        if (do_fast_throw_dust)
            num /= 2;
        for (i = 0; i < 2; i++) {
            if (tr_rng_next_max(&sim->main_rand, num, 31540u) == 0) {
                ds = 6000;
                rc = tr_npc_dust_new(sim, px, py, proj->width, proj->height, 5, 0.0f, 0.0f, 0,
                                     0, 0, 0, 0, 0.8f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.25f,
                                                  proj->velocity.y * 0.25f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.3f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        num = do_fast_throw_dust ? 20 : 40;
        for (f = 0.0f; f < 1.0f; f += 0.1f) {
            if (tr_rng_next_max(&sim->main_rand, num, 31551u) == 0) {
                float ax = op->position.x + (float)(op->width / 2);
                float ay = op->position.y + (float)(op->height / 2);
                float bx = proj_center_x(proj), by = proj_center_y(proj);
                float t = (float)tr_rng_next_double(&sim->main_rand, 31552u);

                ds = 6000;
                rc = tr_npc_dust_new(sim, ax + (bx - ax) * t + -8.0f, ay + (by - ay) * t + -8.0f,
                                     16, 16, 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.3f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.25f,
                                                  proj->velocity.y * 0.25f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 26) {
        rc = tr_npc_dust_new(sim, px, py, proj->width, proj->height, 172,
                             proj->velocity.x * 0.4f, proj->velocity.y * 0.4f, 100, 0, 0, 0, 0,
                             1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f); /* /= 2f */
        return rc;
    }
    if (proj->type == 948 && !proj->wet) {
        float vx = 0.0f, vy = 0.0f;

        rc = tr_npc_dust_new(sim, px, py, proj->width, proj->height, 6,
                             proj->velocity.x * 0.4f, proj->velocity.y * 0.4f, 100, 0, 0, 0, 0,
                             1.2f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 4.0f, 4.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", (vx + proj->velocity.x) / 2.0f,
                                      (vy + proj->velocity.y) / 2.0f);
        return rc;
    }
    if (proj->type == 35) {
        rc = tr_npc_dust_new(sim, px, py, proj->width, proj->height, 6,
                             proj->velocity.x * 0.4f, proj->velocity.y * 0.4f, 100, 0, 0, 0, 0,
                             3.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        return rc;
    }
    if (proj->type == 154) {
        rc = tr_npc_dust_new(sim, px, py, proj->width, proj->height, 115,
                             proj->velocity.x * 0.4f, proj->velocity.y * 0.4f, 140, 0, 0, 0, 0,
                             1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
        return rc;
    }
    return TR_TICK_OK;
}

static int impact_tile_solid(tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y,
                             int32_t *type)
{
    /* Framing.GetTileSafely(x, y): active, Main.tileSolid, !tileSolidTop. */
    size_t id;
    int32_t t;

    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = (int32_t)w->tile_type[id];
    if (type)
        *type = t;
    return sim->world.tile_solid[t] && !sim->world.tile_solid_top[t];
}

/* Projectile.CreateImpactExplosion Projectile.cs 49994-50031 with num = 4. */
int tr_projectile_impact_explosion(tr_tick_sim_t *sim, int32_t mult, float ox, float oy,
                                   int32_t sx, int32_t sy, int32_t ex, int32_t ey, int32_t range,
                                   int *caused)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t i, j, k;
    int rc;

    *caused = 0;
    for (i = sx; i <= ex; i++) {
        for (j = sy; j <= ey; j++) {
            float dx = ox - (float)(i * 16), dy = oy - (float)(j * 16);
            int32_t t = 0, num2;
            size_t id;

            if ((float)sqrt((double)(dx * dx + dy * dy)) > (float)range)
                continue;
            if (!impact_tile_solid(sim, w, i, j, &t) || tr_worldgen_tbl_frame_important(t))
                continue;
            if (impact_tile_solid(sim, w, i, j - 1, NULL))
                continue;
            id = tr_tile_id(w, i, j);
            num2 = tr_worldgen_kill_tile_dust_amount(t, w->state[id].frame_x, 1) * mult;
            for (k = 0; k < num2; k++) {
                int32_t ds = 6000;
                float vx, vy;

                rc = tr_world_make_tile_dust_slot(sim, i, j, t, w->state[id].frame_x,
                                                  w->state[id].frame_y,
                                                  (int32_t)w->liquid[id].amount, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc != TR_TICK_OK)
                    return rc;
                vy -= 3.0f + 4.0f * 1.5f;
                vy *= (float)tr_rng_next_double(&sim->main_rand, 50013u);
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_plus(sim, ds, 4.0f * 0.03f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < num2 - 1; k++) {
                int32_t ds = 6000;
                float vx, vy;

                rc = tr_world_make_tile_dust_slot(sim, i, j, t, w->state[id].frame_x,
                                                  w->state[id].frame_y,
                                                  (int32_t)w->liquid[id].amount, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc != TR_TICK_OK)
                    return rc;
                vy -= 1.0f + 4.0f;
                vy *= (float)tr_rng_next_double(&sim->main_rand, 50021u);
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (num2 > 0)
                *caused = 1;
        }
    }
    return TR_TICK_OK;
}

/* Projectile.CreateImpactExplosion2_FlailTileCollision Projectile.cs
 * 50068-50106. */
static int impact_flail_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float ox,
                             float oy, int caused, float bvx, float bvy)
{
    float nx = 0.0f, ny = 0.0f, num;
    int pass;
    int rc;

    if (!((bvx == 0.0f && bvy == 0.0f) || isnan(bvx) || isnan(bvy))) {
        float inv = 1.0f / (float)sqrt((double)(bvx * bvx + bvy * bvy));

        nx = bvx * inv;
        ny = bvy * inv;
    }
    for (pass = 0; pass < 2; pass++) {
        if (pass == 1 && caused)
            break;
        for (num = 0.0f; num < 8.0f; num += 1.0f) {
            double rad = (double)(num * (3.14159265358979323846f * 2.0f) / 8.0f);
            float c = (float)cos(rad), sn = (float)sin(rad);
            float v3x = (0.0f + (7.0f * c - 0.0f * sn)) * 1.0f;
            float v3y = (0.0f + (7.0f * sn + 0.0f * c)) * 0.7f;
            int32_t ds = 6000;
            float vx, vy;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", pass == 1 ? 100 : (caused ? 0 : 50));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, ds, "color", 127, 127, 127, 127);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", ox + v3x, oy + v3y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            if (pass == 0) {
                vy -= 0.8f;
                vx *= 0.8f;
            } else {
                vy -= 1.0f;
                vx *= 0.4f;
            }
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         0.3f + (float)tr_rng_next_double(&sim->main_rand,
                                                                          50084u) * 0.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, nx * (pass == 0 ? 2.0f : 1.5f),
                                              ny * (pass == 0 ? 2.0f : 1.5f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int flails_type247_extras(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                 tr_tick_player_t *pl, int *flag)
{
    float num20;
    int32_t i;

    /* Projectile.cs 31263-31297. */
    *flag = 0;
    num20 = (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.01f;
    proj->rotation += (proj->velocity.x > 0.0f) ? num20 : (0.0f - num20);
    if (proj->ai[0] == 0.0f)
        proj->rotation += k_two_pi / 15.0f * (float)pl->direction;

    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    {
        float num21 = 600.0f;
        int32_t found = -1;
        float pcx = proj->position.x + (float)(proj->width / 2);
        float pcy = proj->position.y + (float)(proj->height / 2);

        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 20.0f) {
            tr_collision_query_t cq;

            proj->local_ai[0] = 17.0f;
            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            for (i = 0; i < 200 && i < sim->npc_count; i++) {
                const tr_tick_npc_t *n = &sim->npcs[i];
                float dx, dy, d;

                /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
                if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
                      && !n->friendly && !n->immortal))
                    continue;
                dx = pcx - (n->position.x + (float)(n->width / 2));
                dy = pcy - (n->position.y + (float)(n->height / 2));
                d = (float)sqrt((double)(dx * dx + dy * dy));
                if (!(d >= num21)
                    && tr_collision_can_hit(&cq, proj->position.x, proj->position.y, proj->width,
                                            proj->height, n->position.x, n->position.y,
                                            n->width, n->height)) {
                    found = i;
                    num21 = d;
                }
            }
        }
        if (found >= 0) {
            /* Projectile.cs 31286-31293: Center.DirectionTo(npc.Center) * 14. */
            const tr_tick_npc_t *n = &sim->npcs[found];
            float dx = n->position.x + (float)(n->width / 2) - pcx;
            float dy = n->position.y + (float)(n->height / 2) - pcy;
            float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
            int32_t ps = -1, pk = (int32_t)(proj - sim->projectiles);
            int rc;

            proj->local_ai[0] = 0.0f;
            rc = tr_projectile_new(sim, pcx, pcy, dx * inv * 14.0f, dy * inv * 14.0f, 248,
                                   (int32_t)((double)proj->damage / 1.5), proj->knock_back / 2.0f,
                                   sim->world.my_player, 0.0f, 0.0f, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                sim->projectiles[ps].crit += proj->crit;
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
            }
        }
    }
    return TR_TICK_OK;
}

/* NewProjectile(GetProjectileSource_FromThis(), Center, velocity, 928, damage,
 * knockBack, Main.myPlayer) for 757. Projectile.cs 31138 and 31148; the
 * source stacks crit and armor penetration (Projectile.TML.cs 143-159). */
static int spawn_757_child(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t pk = (int32_t)(proj - sim->projectiles);
    int32_t ps = -1;
    int rc;

    if (proj->owner != sim->world.my_player || proj->type != 757)
        return TR_TICK_OK;
    rc = tr_projectile_new(sim, proj_center_x(proj), proj_center_y(proj),
                           proj->velocity.x, proj->velocity.y, 928, proj->damage,
                           proj->knock_back, sim->world.my_player, 0.0f, 0.0f, 0.0f, &ps);
    if (rc != TR_TICK_OK)
        return rc;
    if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
        sim->projectiles[ps].crit += proj->crit;
        sim->projectiles[ps].armor_penetration += proj->armor_penetration;
        sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
        sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_015(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float mcx;
    float mcy;
    float pcx;
    float pcy;
    int do_fast_throw_dust = 0;
    int flag = 1;
    int flag2 = 0;
    int32_t num = 10;
    float num2 = 24.0f;
    float num3 = 800.0f;
    float num4 = 3.0f;
    float num5 = 16.0f;
    float num6 = 6.0f;
    float num7 = 48.0f;
    float num8 = 1.0f;
    float num9 = 14.0f;
    int32_t num11 = 10;
    int32_t num12 = 15;
    int32_t num13 = 10;
    int32_t num14 = 10 + 5; /* num + 5 before the type switch. Projectile.cs 31026. */
    float num15, num16, num17;
    int32_t ai0;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 15 has no sim");
    if (!tr_projectile_style15_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 15 type=%d Projectile.cs 30990",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 15 owner=%d Projectile.cs 30992",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    pcx = player_center_x(pl);
    pcy = player_center_y(pl);
    /* Projectile.cs 30993-30996. */
    if (!pl->active || pl->dead || pl->no_items || player_cced(pl)
        || vec2_dist(proj_center_x(proj), proj_center_y(proj), pcx, pcy) > 900.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 30998-31001. */
    if (sim->world.my_player == proj->owner && sim->world.map_fullscreen) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 31003-31006. */
    if (proj->type == 948 && proj->wet && !proj->lava_wet) {
        /* Only the type field changes; no SetDefaults. */
        proj->type = 947;
        proj->net_update = 1;
    }

    mcx = mounted_center_x(pl);
    mcy = mounted_center_y(pl);

    /* Projectile.cs 31026-31077. Per-type range and speed. */
    switch (proj->type) {
    case 947:
    case 948:
        num = 13;
        num2 = 12.0f;
        num5 = 8.0f;
        num7 = 13.0f;
        break;
    case 25:
        num = 15;
        num2 = 14.0f;
        num5 = 10.0f;
        num7 = 15.0f;
        break;
    case 154:
        num = 15;
        num2 = 15.0f;
        num5 = 11.0f;
        num7 = 16.0f;
        break;
    case 26:
        num = 15;
        num2 = 16.0f;
        num5 = 12.0f;
        num7 = 16.0f;
        break;
    case 35:
        num = 15;
        num2 = 17.0f;
        num5 = 14.0f;
        num7 = 18.0f;
        break;
    case 63:
        num = 13;
        num2 = 21.0f;
        num5 = 20.0f;
        num7 = 24.0f;
        num12 = 12;
        break;
    case 757:
        num = 13;
        num2 = 22.0f;
        num5 = 22.0f;
        num7 = 26.0f;
        num12 = 12;
        break;
    case 247:
        num = 13;
        num2 = 23.0f;
        num12 = 12;
        break;
    default:
        break;
    }

    /* ProjectileLoader.FlailStats is a no-op without mods. Projectile.cs 31080. */

    /* Projectile.cs 31086: 1f / player.inverseMeleeSpeed. */
    num15 = 1.0f / tr_player_inverse_melee_speed(sim, pl);
    num2 *= num15;
    num8 *= num15;
    num9 *= num15;
    num4 *= num15;
    num5 *= num15;
    num6 *= num15;
    num7 *= num15;
    num16 = num2 * (float)num;
    num17 = num16 + 160.0f;

    /* Projectile.cs 31096. */
    proj->local_npc_hit_cooldown = num11;

    if (pl->pulley) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 ChangeDir pulley Projectile.cs 35075");
    }

    ai0 = tr_f32_to_i32(proj->ai[0]);
    switch (ai0) {
    case 0: {
        float origin_x;
        float origin_y;
        float mouse_x;
        float mouse_y;
        float dir_x;
        float dir_y;
        int32_t new_dir;

        /* Projectile.cs 31098-31127. */
        flag2 = 1;
        if (proj->owner != sim->world.my_player) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 case 0 remote owner Projectile.cs 31100");
        }
        origin_x = mcx;
        origin_y = mcy;
        mouse_x = (float)sim->world.mouse_x + sim->world.screen_position.x;
        mouse_y = (float)sim->world.mouse_y + sim->world.screen_position.y;
        if (pl->grav_dir == -1.0f) {
            mouse_y = sim->world.screen_position.y
                + (float)sim->world.screen_height - (float)sim->world.mouse_y;
        }
        /* origin.DirectionTo(mouseWorld).SafeNormalize(UnitX * direction). */
        vec2_normalize(mouse_x - origin_x, mouse_y - origin_y, &dir_x, &dir_y);
        vec2_safe_normalize(dir_x, dir_y, (float)pl->direction, 0.0f,
                            &dir_x, &dir_y);
        new_dir = (dir_x > 0.0f) ? 1 : -1;
        change_dir(pl, new_dir);
        if (pl->channel) {
            /* Spin while held. Projectile.cs 31117-31125 (spinVisualDistance 30). */
            float d = (float)pl->direction;
            double rad;
            float c, sn, vx, vy;

            proj->local_ai[1] += 1.0f;
            rad = (double)(3.14159265358979323846f * 10.0f * (proj->local_ai[1] / 60.0f) * d);
            c = (float)cos(rad);
            sn = (float)sin(rad);
            vx = 0.0f + (d * c - d * sn);
            vy = 0.0f + (d * sn + d * c);
            vy *= 0.8f;
            if (vy * pl->grav_dir > 0.0f)
                vy *= 0.5f;
            set_proj_center(proj, mcx + vx * 30.0f, mcy + vy * 30.0f);
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
            proj->local_npc_hit_cooldown = num12;
            break;
        }
        proj->ai[0] = 1.0f;
        proj->ai[1] = 0.0f;
        proj->velocity.x = dir_x * num2 + pl->velocity.x;
        proj->velocity.y = dir_y * num2 + pl->velocity.y;
        set_proj_center(proj, mcx, mcy);
        proj->net_update = 1;
        reset_local_npc_hit_immunity(proj);
        proj->local_npc_hit_cooldown = num13;
        break;
    }
    case 1: {
        int flag3;

        /* Projectile.cs 31128-31154. */
        do_fast_throw_dust = 1;
        flag3 = proj->ai[1] >= (float)num;
        proj->ai[1] += 1.0f;
        flag3 = flag3
            || (vec2_dist(proj_center_x(proj), proj_center_y(proj), mcx, mcy)
                >= num3);
        if (pl->control_use_item) {
            /* Projectile.cs 31132-31141. */
            proj->ai[0] = 6.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
            proj->velocity.x *= 0.2f;
            proj->velocity.y *= 0.2f;
            rc = spawn_757_child(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
        if (flag3) {
            proj->ai[0] = 2.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
            proj->velocity.x *= 0.3f;
            proj->velocity.y *= 0.3f;
            rc = spawn_757_child(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        change_dir(pl, (pcx < proj_center_x(proj)) ? 1 : -1);
        proj->local_npc_hit_cooldown = num13;
        break;
    }
    case 2: {
        float dist;
        float dir_x;
        float dir_y;
        float vx;
        float vy;

        /* Projectile.cs 31156-31175. */
        dist = vec2_dist(proj_center_x(proj), proj_center_y(proj), mcx, mcy);
        /* DirectionTo then SafeNormalize re-normalizes. Projectile.cs 31157. */
        vec2_normalize(mcx - proj_center_x(proj), mcy - proj_center_y(proj),
                       &dir_x, &dir_y);
        vec2_safe_normalize(dir_x, dir_y, 0.0f, 0.0f, &dir_x, &dir_y);
        if (dist <= num5) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (pl->control_use_item) {
            /* Projectile.cs 31163-31168: no ChangeDir on this arm. */
            proj->ai[0] = 6.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
            proj->velocity.x *= 0.2f;
            proj->velocity.y *= 0.2f;
            break;
        }
        proj->velocity.x *= 0.98f;
        proj->velocity.y *= 0.98f;
        vec2_move_towards(proj->velocity.x, proj->velocity.y,
                          dir_x * num5, dir_y * num5, num4, &vx, &vy);
        proj->velocity.x = vx;
        proj->velocity.y = vy;
        change_dir(pl, (pcx < proj_center_x(proj)) ? 1 : -1);
        break;
    }
    case 3: {
        /* Held after the throw. Projectile.cs 31177-31214. */
        float num18, dx, dy, vx, vy;
        int flag4;

        if (!pl->control_use_item) {
            proj->ai[0] = 4.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
            break;
        }
        num18 = vec2_dist(proj_center_x(proj), proj_center_y(proj), mcx, mcy);
        proj->tile_collide = proj->ai[1] == 1.0f;
        flag4 = num18 <= num16;
        if (flag4 != proj->tile_collide) {
            proj->tile_collide = (uint8_t)flag4;
            proj->ai[1] = flag4 ? 1.0f : 0.0f;
            proj->net_update = 1;
        }
        if (num18 > 60.0f) {
            vec2_normalize(mcx - proj_center_x(proj), mcy - proj_center_y(proj), &dx, &dy);
            vec2_safe_normalize(dx, dy, 0.0f, 0.0f, &dx, &dy);
            if (num18 >= num16) {
                proj->velocity.x *= 0.5f;
                proj->velocity.y *= 0.5f;
                vec2_move_towards(proj->velocity.x, proj->velocity.y, dx * num9, dy * num9,
                                  num9, &vx, &vy);
                proj->velocity.x = vx;
                proj->velocity.y = vy;
                vec2_normalize(mcx - proj_center_x(proj), mcy - proj_center_y(proj), &dx, &dy);
                vec2_safe_normalize(dx, dy, 0.0f, 0.0f, &dx, &dy);
            }
            proj->velocity.x *= 0.98f;
            proj->velocity.y *= 0.98f;
            vec2_move_towards(proj->velocity.x, proj->velocity.y, dx * num9, dy * num9, num8,
                              &vx, &vy);
            proj->velocity.x = vx;
            proj->velocity.y = vy;
        } else {
            if (vec2_len(proj->velocity.x, proj->velocity.y) < 6.0f) {
                proj->velocity.x *= 0.96f;
                proj->velocity.y += 0.2f;
            }
            if (pl->velocity.x == 0.0f)
                proj->velocity.x *= 0.96f;
        }
        change_dir(pl, (pcx < proj_center_x(proj)) ? 1 : -1);
        break;
    }
    case 4: {
        /* Return. Projectile.cs 31216-31234. */
        float dx, dy, vx, vy, tx, ty, ux, uy;

        proj->tile_collide = 0;
        vec2_normalize(mcx - proj_center_x(proj), mcy - proj_center_y(proj), &dx, &dy);
        vec2_safe_normalize(dx, dy, 0.0f, 0.0f, &dx, &dy);
        if (vec2_dist(proj_center_x(proj), proj_center_y(proj), mcx, mcy) <= num7)
            return tr_projectile_kill(sim, proj);
        proj->velocity.x *= 0.98f;
        proj->velocity.y *= 0.98f;
        vec2_move_towards(proj->velocity.x, proj->velocity.y, dx * num7, dy * num7, num6, &vx,
                          &vy);
        proj->velocity.x = vx;
        proj->velocity.y = vy;
        tx = proj_center_x(proj) + proj->velocity.x;
        ty = proj_center_y(proj) + proj->velocity.y;
        /* mountedCenter.DirectionFrom(target) then SafeNormalize. */
        vec2_normalize(mcx - tx, mcy - ty, &ux, &uy);
        vec2_safe_normalize(ux, uy, 0.0f, 0.0f, &ux, &uy);
        if (dx * ux + dy * uy < 0.0f)
            return tr_projectile_kill(sim, proj);
        change_dir(pl, (pcx < proj_center_x(proj)) ? 1 : -1);
        break;
    }
    case 5: {
        /* Bounce after a swing-out impact. Projectile.cs 31236-31247. */
        float a1 = proj->ai[1];

        proj->ai[1] += 1.0f;
        if (a1 >= (float)num14) {
            proj->ai[0] = 6.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        } else {
            proj->local_npc_hit_cooldown = num13;
            proj->velocity.y += 0.6f;
            proj->velocity.x *= 0.95f;
            change_dir(pl, (pcx < proj_center_x(proj)) ? 1 : -1);
        }
        break;
    }
    case 6:
        /* Dragged. Projectile.cs 31249-31260. */
        if (!pl->control_use_item
            || vec2_dist(proj_center_x(proj), proj_center_y(proj), mcx, mcy) > num17) {
            proj->ai[0] = 4.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
            break;
        }
        if (!proj->shimmer_wet)
            proj->velocity.y += 0.8f;
        proj->velocity.x *= 0.95f;
        change_dir(pl, (pcx < proj_center_x(proj)) ? 1 : -1);
        break;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 ai[0]=%d Projectile.cs 31097",
                                (int)ai0);
    }

    if (proj->type == 247) {
        rc = flails_type247_extras(sim, proj, pl, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 31299-31316. */
    proj->direction = (proj->velocity.x > 0.0f) ? 1 : -1;
    proj->sprite_direction = proj->direction;
    proj->owner_hit_check = flag2 ? 1 : 0;
    if (flag) {
        if (vec2_len(proj->velocity.x, proj->velocity.y) > 1.0f)
            proj->rotation = vec2_to_rotation(proj->velocity.x, proj->velocity.y)
                + proj->velocity.x * 0.1f;
        else
            proj->rotation += proj->velocity.x * 0.1f;
    }

    proj->time_left = 2;
    pl->held_proj = proj->who_am_i;
    set_dummy_item_time(pl, 2);
    {
        float from_x;
        float from_y;
        vec2_normalize(proj_center_x(proj) - mcx, proj_center_y(proj) - mcy,
                       &from_x, &from_y);
        pl->item_rotation = vec2_to_rotation(from_x, from_y);
        if (proj_center_x(proj) < mcx)
            pl->item_rotation += k_pi;
        pl->item_rotation = wrap_angle(pl->item_rotation);
    }
    return flails_dust(sim, proj, do_fast_throw_dust);
}

int tr_projectile_ai_style_015_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int32_t num2 = 0;
    tr_tick_vec2_t vector;
    float num3 = 0.2f;
    int i;
    int rc;
    tr_tick_vec2_t saved;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 15 collide has no sim");
    if (!tr_projectile_style15_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 15 type=%d Projectile.cs 14919",
                                (int)proj->type);
    }

    /* AI_015_HandleMovementCollision. Projectile.cs 30925-30981. */
    vector = proj->velocity;
    if (proj->ai[0] == 1.0f || proj->ai[0] == 5.0f)
        num3 = 0.4f;
    if (proj->ai[0] == 6.0f)
        num3 = 0.0f;

    if (last.x != proj->velocity.x) {
        if (fabsf(last.x) > 4.0f)
            num2 = 1;
        proj->velocity.x = (0.0f - last.x) * num3;
        proj->local_ai[0] += 1.0f;
    }
    if (last.y != proj->velocity.y) {
        if (fabsf(last.y) > 4.0f)
            num2 = 1;
        proj->velocity.y = (0.0f - last.y) * num3;
        proj->local_ai[0] += 1.0f;
    }

    if (proj->ai[0] == 1.0f) {
        /* Swing-out impact. Projectile.cs 30953-30963. */
        int32_t sx = tr_f32_to_i32(proj->position.x) >> 4;
        int32_t sy = tr_f32_to_i32(proj->position.y) >> 4;
        int32_t ex = tr_f32_to_i32(proj->position.x + (float)proj->width) >> 4;
        int32_t ey = tr_f32_to_i32(proj->position.y + (float)proj->height) >> 4;
        float ocx = proj->position.x + (float)(proj->width / 2);
        float ocy = proj->position.y + (float)(proj->height / 2);
        int caused = 0;

        proj->ai[0] = 5.0f;
        proj->local_npc_hit_cooldown = 10;
        proj->net_update = 1;
        num2 = 2;
        rc = tr_projectile_impact_explosion(sim, 2, ocx, ocy, sx, sy, ex, ey, proj->width,
                                            &caused);
        if (rc == TR_TICK_OK)
            rc = impact_flail_dust(sim, proj, ocx, ocy, caused, vector.x, vector.y);
        if (rc != TR_TICK_OK)
            return rc;
        proj->position.x -= vector.x;
        proj->position.y -= vector.y;
    }

    if (num2 > 0) {
        proj->net_update = 1;
        saved = proj->velocity;
        proj->velocity = vector;
        for (i = 0; i < num2; i++) {
            rc = tr_projectile_hit_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->velocity = saved;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 30971. */
    }

    if (proj->ai[0] != 3.0f && proj->ai[0] != 0.0f && proj->ai[0] != 5.0f
        && proj->ai[0] != 6.0f && proj->local_ai[0] >= 10.0f) {
        proj->ai[0] = 4.0f;
        proj->net_update = 1;
    }

    if (proj->wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 wetVelocity bounce Projectile.cs 30979");
    }
    return TR_TICK_OK;
}
