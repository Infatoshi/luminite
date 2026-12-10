/* Projectile.Update phase. Census phases.json name=projectile.
 * Oracle: Projectile.cs 12986-13500 (Update), 13510-13616
 * (UpdateEnchantmentVisuals / EmitEnchantmentVisualsAt), VanillaAI at 16716,
 * AI_001 at 38211, HandleMovement at 13654, Kill at 50708.
 */

#include "terraria/world/dust_update.h"
#include "terraria/world/update_world.h"
#include "terraria/rotate.h"
#include "terraria/projectile/projectile.h"
#include "terraria/world/wiring.h"
#include "terraria/projectile/explosion.h"
#include "terraria/projectile/projectile_switch_tiles.h"

#include "terraria/player/fishing.h"
#include "terraria/player/player.h"
#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/tile_collision.h"
#include "terraria/item/item.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/projectile_defaults.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world/tile_frame.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

#define PL_ADD(r, g, b) do { rc = tr_light_add(sim, (int32_t)((pr->position.x + (float)(pr->width / 2)) / 16.0f), \
        (int32_t)((pr->position.y + (float)(pr->height / 2)) / 16.0f), (r), (g), (b)); if (rc != TR_TICK_OK) return rc; } while (0)
#define PL_UNIMP(m) return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "UNIMPLEMENTED " m)
/* Projectile.cs:12972-12977 (type 870) and the held 4776 light
 * (Player.cs:41400): Utils.PlotTileArea (Utils.cs:1376) from a tile with DelegateMethods.SpreadLightOpen_StopForSolids
 * (DelegateMethods.cs:587, radius 4.5), then the centre light. The flood keeps
 * the C# list order, duplicates included (a point queued twice is plotted
 * twice). */
int tr_light_plot_spread_open(tr_tick_sim_t *sim, int32_t px, int32_t py, float r, float g,
                              float b)
{
    enum { CAP = 4096 };
    /* Per-call scratch: cleared or rewritten before every read (docs/mutable-statics.tsv);
     * per thread. */
    static _Thread_local int32_t cur_x[CAP], cur_y[CAP], nxt_x[CAP], nxt_y[CAP];
    static _Thread_local uint8_t seen[64][64];
    const tr_world_t *w = &sim->ck->world;
    int32_t ncur, nnxt = 0, k;
    int rc;
    memset(seen, 0, sizeof(seen));
    if (px >= 0 && py >= 0 && px < sim->world.max_tiles_x && py < sim->world.max_tiles_y) {
        nxt_x[0] = px;
        nxt_y[0] = py;
        nnxt = 1;
    }
    while (nnxt > 0) {
        ncur = nnxt;
        memcpy(cur_x, nxt_x, sizeof(int32_t) * (size_t)ncur);
        memcpy(cur_y, nxt_y, sizeof(int32_t) * (size_t)ncur);
        nnxt = 0;
        for (k = 0; k < ncur; k++) {
            int32_t x = cur_x[k], y = cur_y[k];
            int32_t dx = x - px + 32, dy = y - py + 32;
            int plotted = 0;
            float ddx, ddy;
            if (x < 1 || y < 1 || x >= sim->world.max_tiles_x - 1 || y >= sim->world.max_tiles_y - 1)
                continue;
            if (dx < 0 || dy < 0 || dx >= 64 || dy >= 64)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "spread light outside its window");
            seen[dx][dy] = 1;
            /* SpreadLightOpen_StopForSolids: Vector2.Distance(v2_1, (x, y)) > 4.5. */
            ddx = (float)px - (float)x;
            ddy = (float)py - (float)y;
            if (!(sqrtf(ddx * ddx + ddy * ddy) > 4.5f)) {
                size_t id = tr_tile_id(w, x, y);
                uint32_t bits = w->state[id].bits;
                int32_t t = (int32_t)w->tile_type[id];
                if ((bits & TR_STATE_ACTIVE) == 0 || (bits & TR_STATE_ACTUATED) != 0
                    || (t < 699 && sim->world.tile_solid_top[t]) || !(t < 699 && sim->world.tile_solid[t])) {
                    rc = tr_light_add(sim, x, y, r, g, b);
                    if (rc != TR_TICK_OK)
                        return rc;
                    plotted = 1;
                }
            }
            if (plotted) {
                static const int32_t ox[4] = { -1, 1, 0, 0 }, oy[4] = { 0, 0, -1, 1 };
                int q;
                for (q = 0; q < 4; q++) {
                    int32_t nx = x + ox[q], ny = y + oy[q];
                    int32_t ex = nx - px + 32, ey = ny - py + 32;
                    if (ex >= 0 && ey >= 0 && ex < 64 && ey < 64 && seen[ex][ey])
                        continue;
                    if (nnxt >= CAP)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "spread light queue overflow");
                    nxt_x[nnxt] = nx;
                    nxt_y[nnxt] = ny;
                    nnxt++;
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int proj_spread_light(tr_tick_sim_t *sim, const tr_tick_projectile_t *pr, float r, float g, float b)
{
    float cx = pr->position.x + (float)(pr->width / 2);
    float cy = pr->position.y + (float)(pr->height / 2);
    int rc = tr_light_plot_spread_open(sim, (int32_t)cx >> 4, (int32_t)cy >> 4, r, g, b);

    if (rc != TR_TICK_OK)
        return rc;
    /* Lighting.AddLight(base.Center, rgb). */
    return tr_light_add_pos(sim, cx, cy, r, g, b);
}
#define PL_SPREAD(r, g, b) do { rc = proj_spread_light(sim, pr, (r), (g), (b)); if (rc != TR_TICK_OK) return rc; } while (0)
#include "proj_light.inc"

enum { TR_PROJ_MAX = 1000 };

static int proj_type_ok(int32_t type)
{
    return type >= 0 && type < TR_PROJ_SETS_COUNT;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int vec_eq(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return a.x == b.x && a.y == b.y;
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    tr_tick_vec2_t z;
    float len;
    z.x = 0.0f;
    z.y = 0.0f;
    if (v.x == 0.0f && v.y == 0.0f)
        return z;
    if (v.x != v.x || v.y != v.y)
        return z;
    /* FNA Vector2.Normalize multiplies by the reciprocal (Vector2.cs
     * 712-718); dividing differs in the last bit (critters lane). */
    len = 1.0f / vec_len(v);
    z.x = v.x * len;
    z.y = v.y * len;
    return z;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->wall_type)
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

static int16_t tile_frame_x_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

static int tile_nactive_at(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static int tile_half_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static uint32_t tile_slope_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_SLOPE_MASK)
        >> TR_STATE_SLOPE_SHIFT;
}

/* Match C# `new Projectile()` field initializers. Projectile.cs 67-418,
 * Entity.cs 21-68. LuminiteTickPhases.cs 289-290 ignoreErrors catch. */
static void construct_new(tr_tick_projectile_t *p);

void tr_projectile_construct_new(tr_tick_projectile_t *p)
{
    construct_new(p);
}

static void construct_new(tr_tick_projectile_t *p)
{
    memset(p, 0, sizeof(*p));
    p->direction = 1;
    p->sprite_direction = 1;
    p->scale = 1.0f;
    p->step_speed = 1.0f;
    p->owner = 255;
    p->owner_hit_check_distance = 1000.0f;
    p->penetrate = 1;
    p->max_penetrate = 1;
    p->proj_u_uid = -1;
    p->local_npc_hit_cooldown = -2;
    p->id_static_npc_hit_cooldown = -1;
    p->name_override = -1;
    p->misc_text = -1;
}

static int proj_counts_as_melee(int32_t type);
static int proj_counts_as_ranged(int32_t type);
static float rng_next_float(tr_tick_sim_t *sim, uint32_t site);
static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot);
static tr_tick_gore_t *gore_slot_obj(tr_tick_sim_t *sim, int32_t slot);
static void gore_mul_vel(tr_tick_gore_t *g, float s);
static void gore_add_vel(tr_tick_gore_t *g, float dx, float dy);
static int item_new_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                         int32_t width, int32_t height, int32_t type,
                         int32_t stack, int clear_grab);
static int projectile_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h);
static float vec_to_rotation(tr_tick_vec2_t v);
static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians);
static tr_tick_vec2_t vec_rotated_by_random(tr_tick_sim_t *sim, tr_tick_vec2_t p,
                                            double max_rad, uint32_t site);
static tr_tick_vec2_t next_vector2_square(tr_tick_sim_t *sim, float min, float max,
                                          uint32_t site);
static int32_t math_sign_f(float v);
static int32_t find_closest_player(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   int32_t width, int32_t height);
static int32_t get_by_uuid(const tr_tick_sim_t *sim, int32_t owner, int32_t uuid);
static int can_hit_melee_player(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                const tr_tick_player_t *owner,
                                const tr_tick_player_t *ent);
static int proj_is_damage_dodgable(const tr_tick_projectile_t *proj);
static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name);
static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name);

/* Projectile.oldRot[j]; the unbound tail (j >= 10) is read from the
 * checkpoint tree. Returns -1 past oldRot.Length. */
int tr_projectile_old_rot_at(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t j,
                             float *out)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj, *arr;
    int32_t slot = (int32_t)(proj - sim->projectiles);

    if (j >= 0 && j < 10) {
        *out = proj->old_rot[j];
        return 0;
    }
    if (!sim->ck || slot < 0 || j < 0)
        return -1;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST)
        || slot >= f->value.n)
        return -1;
    obj = &f->value.u.seq.items[slot];
    arr = ck_obj_field(obj, "oldRot");
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || j >= arr->n
        || arr->u.seq.items[j].kind != TR_CK_KIND_F32)
        return -1;
    *out = arr->u.seq.items[j].u.f32;
    return 0;
}

/* Projectile.oldPos[j] with the unbound tail (j >= 10) read from the
 * checkpoint tree. Returns -1 past oldPos.Length (critters lane). */
int tr_projectile_old_pos_at(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t j,
                             tr_tick_vec2_t *out)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj, *arr;
    int32_t slot = (int32_t)(proj - sim->projectiles);
    if (j >= 0 && j < 10) {
        *out = proj->old_pos[j];
        return 0;
    }
    if (!sim->ck || slot < 0 || j < 0)
        return -1;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST)
        || slot >= f->value.n)
        return -1;
    obj = &f->value.u.seq.items[slot];
    arr = ck_obj_field(obj, "oldPos");
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || j >= arr->n
        || arr->u.seq.items[j].kind != TR_CK_KIND_VEC2)
        return -1;
    out->x = arr->u.seq.items[j].u.vec2.x;
    out->y = arr->u.seq.items[j].u.vec2.y;
    return 0;
}

static int vanilla_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.VanillaAI. Projectile.cs 16716. */
    if (proj->ai_style == 0)
        return tr_projectile_ai_style_000(sim, proj);
    if (proj->ai_style == 1)
        return tr_projectile_ai_style_001(sim, proj);
    if (proj->ai_style == 2)
        return tr_projectile_ai_style_002(sim, proj);
    if (proj->ai_style == 3)
        return tr_projectile_ai_style_003(sim, proj);
    if (proj->ai_style == 4)
        return tr_projectile_ai_style_004(sim, proj);
    if (proj->ai_style == 5)
        return tr_projectile_ai_style_005(sim, proj);
    if (proj->ai_style == 6)
        return tr_projectile_ai_style_006(sim, proj);
    if (proj->ai_style == 7)
        return tr_projectile_ai_style_007(sim, proj);
    if (proj->ai_style == 8)
        return tr_projectile_ai_style_008(sim, proj);
    if (proj->ai_style == 9)
        return tr_projectile_ai_style_009(sim, proj);
    if (proj->ai_style == 10)
        return tr_projectile_ai_style_010(sim, proj);
    if (proj->ai_style == 11)
        return tr_projectile_ai_style_011(sim, proj);
    if (proj->ai_style == 12)
        return tr_projectile_ai_style_012(sim, proj);
    if (proj->ai_style == 13)
        return tr_projectile_ai_style_013(sim, proj);
    if (proj->ai_style == 14) {
        if (proj->type == 870)
            return tr_projectile_ai_style_170_from_style14(sim, proj);
        return tr_projectile_ai_style_014(sim, proj);
    }
    if (proj->ai_style == 15)
        return tr_projectile_ai_style_015(sim, proj);
    if (proj->ai_style == 16)
        return tr_projectile_ai_style_016(sim, proj);
    if (proj->ai_style == 129)
        return tr_projectile_ai_style_129(sim, proj);
    if (proj->ai_style == 132)
        return tr_projectile_ai_style_132(sim, proj);
    if (proj->ai_style == 133)
        return tr_projectile_ai_style_133(sim, proj);
    if (proj->ai_style == 146)
        return tr_projectile_ai_style_146(sim, proj);
    if (proj->ai_style == 17)
        return tr_projectile_ai_style_017(sim, proj);
    if (proj->ai_style == 18)
        return tr_projectile_ai_style_018(sim, proj);
    if (proj->ai_style == 19)
        return tr_projectile_ai_style_019(sim, proj);
    if (proj->ai_style == 20)
        return tr_projectile_ai_style_020(sim, proj);
    if (proj->ai_style == 21)
        return tr_projectile_ai_style_021(sim, proj);
    if (proj->ai_style == 22)
        return tr_projectile_ai_style_022(sim, proj);
    if (proj->ai_style == 23)
        return tr_projectile_ai_style_023(sim, proj);
    if (proj->ai_style == 24)
        return tr_projectile_ai_style_024(sim, proj);
    if (proj->ai_style == 25)
        return tr_projectile_ai_style_025(sim, proj);
    if (proj->ai_style == 26)
        return tr_projectile_ai_style_026(sim, proj);
    if (proj->ai_style == 27)
        return tr_projectile_ai_style_027(sim, proj);
    if (proj->ai_style == 28)
        return tr_projectile_ai_style_028(sim, proj);
    if (proj->ai_style == 29)
        return tr_projectile_ai_style_029(sim, proj);
    if (proj->ai_style == 30)
        return tr_projectile_ai_style_030(sim, proj);
    if (proj->ai_style == 31)
        return tr_projectile_ai_style_031(sim, proj);
    if (proj->ai_style == 32)
        return tr_projectile_ai_style_032(sim, proj);
    if (proj->ai_style == 33)
        return tr_projectile_ai_style_033(sim, proj);
    if (proj->ai_style == 34)
        return tr_projectile_ai_style_034(sim, proj);
    if (proj->ai_style == 35)
        return tr_projectile_ai_style_035(sim, proj);
    if (proj->ai_style == 36)
        return tr_projectile_ai_style_036(sim, proj);
    if (proj->ai_style == 37)
        return tr_projectile_ai_style_037(sim, proj);
    if (proj->ai_style == 38)
        return tr_projectile_ai_style_038(sim, proj);
    if (proj->ai_style == 39)
        return tr_projectile_ai_style_039(sim, proj);
    if (proj->ai_style == 141)
        return tr_projectile_ai_style_141(sim, proj);
    if (proj->ai_style == 140)
        return tr_projectile_ai_style_140(sim, proj);
    if (proj->ai_style == 114)
        return tr_projectile_ai_style_114(sim, proj);
    if (proj->ai_style == 142 || proj->ai_style == 143)
        return tr_projectile_ai_style_142(sim, proj);
    if (proj->ai_style == 123)
        return tr_projectile_ai_style_123(sim, proj);
    if (proj->ai_style == 126)
        return tr_projectile_ai_style_126(sim, proj);
    if (proj->ai_style == 40)
        return tr_projectile_ai_style_040(sim, proj);
    if (proj->ai_style == 41)
        return tr_projectile_ai_style_041(sim, proj);
    if (proj->ai_style == 42)
        return tr_projectile_ai_style_042(sim, proj);
    if (proj->ai_style == 43)
        return tr_projectile_ai_style_043(sim, proj);
    if (proj->ai_style == 44)
        return tr_projectile_ai_style_044(sim, proj);
    if (proj->ai_style == 45)
        return tr_projectile_ai_style_045(sim, proj);
    if (proj->ai_style == 46)
        return tr_projectile_ai_style_046(sim, proj);
    if (proj->ai_style == 48)
        return tr_projectile_ai_style_048(sim, proj);
    if (proj->ai_style == 49)
        return tr_projectile_ai_style_049(sim, proj);
    if (proj->ai_style == 50)
        return tr_projectile_ai_style_050(sim, proj);
    if (proj->ai_style == 51)
        return tr_projectile_ai_style_051(sim, proj);
    if (proj->ai_style == 52)
        return tr_projectile_ai_style_052(sim, proj);
    if (proj->ai_style == 53)
        return tr_projectile_ai_style_053(sim, proj);
    if (proj->ai_style == 54)
        return tr_projectile_ai_style_054(sim, proj);
    if (proj->ai_style == 55)
        return tr_projectile_ai_style_055(sim, proj);
    if (proj->ai_style == 57)
        return tr_projectile_ai_style_057(sim, proj);
    if (proj->ai_style == 58)
        return tr_projectile_ai_style_058(sim, proj);
    if (proj->ai_style == 59)
        return tr_projectile_ai_style_059(sim, proj);
    if (proj->ai_style == 115)
        return tr_projectile_ai_style_115(sim, proj);
    if (proj->ai_style == 116)
        return tr_projectile_ai_style_116(sim, proj);
    if (proj->ai_style == 60)
        return tr_projectile_ai_style_060(sim, proj);
    if (proj->ai_style == 61)
        return tr_projectile_ai_style_061(sim, proj);
    if (proj->ai_style == 62)
        return tr_projectile_ai_style_062(sim, proj);
    if (proj->ai_style == 63)
        return tr_projectile_ai_style_063(sim, proj);
    if (proj->ai_style == 64)
        return tr_projectile_ai_style_064(sim, proj);
    if (proj->ai_style == 65)
        return tr_projectile_ai_style_065(sim, proj);
    if (proj->ai_style == 67)
        return tr_projectile_ai_style_067(sim, proj);
    if (proj->ai_style == 68)
        return tr_projectile_ai_style_068(sim, proj);
    if (proj->ai_style == 70)
        return tr_projectile_ai_style_070(sim, proj);
    if (proj->ai_style == 71)
        return tr_projectile_ai_style_071(sim, proj);
    if (proj->ai_style == 72)
        return tr_projectile_ai_style_072(sim, proj);
    if (proj->ai_style == 69)
        return tr_projectile_ai_style_069(sim, proj);
    if (proj->ai_style == 73)
        return tr_projectile_ai_style_073(sim, proj);
    if (proj->ai_style == 74)
        return tr_projectile_ai_style_074(sim, proj);
    if (proj->ai_style == 75)
        return tr_projectile_ai_style_075(sim, proj);
    if (proj->ai_style == 76)
        return tr_projectile_ai_style_076(sim, proj);
    if (proj->ai_style == 77)
        return tr_projectile_ai_style_077(sim, proj);
    if (proj->ai_style == 78)
        return tr_projectile_ai_style_078(sim, proj);
    if (proj->ai_style == 79)
        return tr_projectile_ai_style_079(sim, proj);
    if (proj->ai_style == 80)
        return tr_projectile_ai_style_080(sim, proj);
    if (proj->ai_style == 84)
        return tr_projectile_ai_style_084(sim, proj);
    if (proj->ai_style == 86)
        return tr_projectile_ai_style_086(sim, proj);
    if (proj->ai_style == 87)
        return tr_projectile_ai_style_087(sim, proj);
    if (proj->ai_style == 91)
        return tr_projectile_ai_style_091(sim, proj);
    if (proj->ai_style == 92)
        return tr_projectile_ai_style_092(sim, proj);
    if (proj->ai_style == 93)
        return tr_projectile_ai_style_093(sim, proj);
    if (proj->ai_style == 94)
        return tr_projectile_ai_style_094(sim, proj);
    if (proj->ai_style == 95)
        return tr_projectile_ai_style_095(sim, proj);
    if (proj->ai_style == 96)
        return tr_projectile_ai_style_096(sim, proj);
    if (proj->ai_style == 99)
        return tr_projectile_ai_style_099(sim, proj);
    if (proj->ai_style == 100)
        return tr_projectile_ai_style_100(sim, proj);
    if (proj->ai_style == 66)
        return tr_projectile_ai_style_066(sim, proj);
    if (proj->ai_style == 88)
        return tr_projectile_ai_style_088(sim, proj);
    if (proj->ai_style == 89)
        return tr_projectile_ai_style_089(sim, proj);
    if (proj->ai_style == 102)
        return tr_projectile_ai_style_102(sim, proj);
    if (proj->ai_style == 104)
        return tr_projectile_ai_style_104(sim, proj);
    if (proj->ai_style == 105)
        return tr_projectile_ai_style_105(sim, proj);
    if (proj->ai_style == 106)
        return tr_projectile_ai_style_106(sim, proj);
    if (proj->ai_style == 108)
        return tr_projectile_ai_style_108(sim, proj);
    if (proj->ai_style == 112)
        return tr_projectile_ai_style_112(sim, proj);
    if (proj->ai_style == 111)
        return tr_projectile_ai_style_111(sim, proj);
    if (proj->ai_style == 109)
        return tr_projectile_ai_style_109(sim, proj);
    if (proj->ai_style == 110)
        return tr_projectile_ai_style_110(sim, proj);
    if (proj->ai_style == 127)
        return tr_projectile_ai_style_127(sim, proj);
    if (proj->ai_style == 128)
        return tr_projectile_ai_style_128(sim, proj);
    if (proj->ai_style == 113)
        return tr_projectile_ai_style_113(sim, proj);
    if (proj->ai_style == 117)
        return tr_projectile_ai_style_117(sim, proj);
    if (proj->ai_style == 120)
        return tr_projectile_ai_style_120(sim, proj);
    if (proj->ai_style == 121)
        return tr_projectile_ai_style_121(sim, proj);
    if (proj->ai_style == 124)
        return tr_projectile_ai_style_124(sim, proj);
    if (proj->ai_style == 125)
        return tr_projectile_ai_style_125(sim, proj);
    if (proj->ai_style == 150)
        return tr_projectile_ai_style_150(sim, proj);
    if (proj->ai_style == 90)
        return tr_projectile_ai_style_090(sim, proj);
    if (proj->ai_style == 101)
        return tr_projectile_ai_style_101(sim, proj);
    if (proj->ai_style == 47)
        return tr_projectile_ai_style_047(sim, proj);
    if (proj->ai_style == 130)
        return tr_projectile_ai_style_130(sim, proj);
    if (proj->ai_style == 131)
        return tr_projectile_ai_style_131(sim, proj);
    if (proj->ai_style == 134)
        return tr_projectile_ai_style_134(sim, proj);
    if (proj->ai_style == 98)
        return tr_projectile_ai_style_098(sim, proj);
    if (proj->ai_style == 107)
        return tr_projectile_ai_style_107(sim, proj);
    if (proj->ai_style == 103)
        return tr_projectile_ai_style_103(sim, proj);
    if (proj->ai_style == 122)
        return tr_projectile_ai_style_122(sim, proj);
    if (proj->ai_style == 81)
        return tr_projectile_ai_style_081(sim, proj);
    if (proj->ai_style == 97)
        return tr_projectile_ai_style_097(sim, proj);
    if (proj->ai_style == 118 || proj->ai_style == 119)
        return tr_projectile_ai_style_118(sim, proj);
    if (proj->ai_style == 82)
        return tr_projectile_ai_style_082(sim, proj);
    if (proj->ai_style == 83)
        return tr_projectile_ai_style_083(sim, proj);
    if (proj->ai_style == 85)
        return tr_projectile_ai_style_085(sim, proj);
    if (proj->ai_style == 135)
        return tr_projectile_ai_style_135(sim, proj);
    if (proj->ai_style == 136)
        return tr_projectile_ai_style_136(sim, proj);
    if (proj->ai_style == 56)
        return tr_projectile_ai_style_056(sim, proj);
    if (proj->ai_style == 194)
        return tr_projectile_ai_style_194(sim, proj);
    if (proj->ai_style == 137)
        return tr_projectile_ai_style_137(sim, proj);
    if (proj->ai_style == 139)
        return tr_projectile_ai_style_139(sim, proj);
    if (proj->ai_style == 161)
        return tr_projectile_ai_style_161(sim, proj);
    if (proj->ai_style == 138)
        return tr_projectile_ai_style_138(sim, proj);
    if (proj->ai_style == 157)
        return tr_projectile_ai_style_157(sim, proj);
    if (proj->ai_style == 163)
        return tr_projectile_ai_style_163(sim, proj);
    if (proj->ai_style == 147)
        return tr_projectile_ai_style_147(sim, proj);
    if (proj->ai_style == 148)
        return tr_projectile_ai_style_148(sim, proj);
    if (proj->ai_style == 159)
        return tr_projectile_ai_style_159(sim, proj);
    if (proj->ai_style == 160)
        return tr_projectile_ai_style_160(sim, proj);
    if (proj->ai_style == 153)
        return tr_projectile_ai_style_153(sim, proj);
    if (proj->ai_style == 149)
        return tr_projectile_ai_style_149(sim, proj);
    if (proj->ai_style == 189)
        return tr_projectile_ai_style_189(sim, proj);
    if (proj->ai_style == 194)
        return tr_projectile_ai_style_194(sim, proj);
    if (proj->ai_style == 144)
        return tr_projectile_ai_style_144(sim, proj);
    if (proj->ai_style == 145)
        return tr_projectile_ai_style_145(sim, proj);
    if (proj->ai_style == 151)
        return tr_projectile_ai_style_151(sim, proj);
    if (proj->ai_style == 152)
        return tr_projectile_ai_style_152(sim, proj);
    if (proj->ai_style == 154)
        return tr_projectile_ai_style_154(sim, proj);
    if (proj->ai_style == 167)
        return tr_projectile_ai_style_167(sim, proj);
    if (proj->ai_style == 175)
        return tr_projectile_ai_style_175(sim, proj);
    if (proj->ai_style == 178)
        return tr_projectile_ai_style_178(sim, proj);
    if (proj->ai_style == 179)
        return tr_projectile_ai_style_179(sim, proj);
    if (proj->ai_style == 180)
        return tr_projectile_ai_style_180(sim, proj);
    if (proj->ai_style == 155)
        return tr_projectile_ai_style_155(sim, proj);
    if (proj->ai_style == 166)
        return tr_projectile_ai_style_166(sim, proj);
    if (proj->ai_style == 176)
        return tr_projectile_ai_style_176(sim, proj);
    if (proj->ai_style == 181)
        return tr_projectile_ai_style_181(sim, proj);
    if (proj->ai_style == 185)
        return tr_projectile_ai_style_185(sim, proj);
    if (proj->ai_style == 186)
        return tr_projectile_ai_style_186(sim, proj);
    if (proj->ai_style == 177)
        return tr_projectile_ai_style_177(sim, proj);
    if (proj->ai_style == 184)
        return tr_projectile_ai_style_184(sim, proj);
    if (proj->ai_style == 169)
        return tr_projectile_ai_style_169(sim, proj);
    if (proj->ai_style == 172)
        return tr_projectile_ai_style_172(sim, proj);
    if (proj->ai_style == 173)
        return tr_projectile_ai_style_173(sim, proj);
    if (proj->ai_style == 188)
        return tr_projectile_ai_style_188(sim, proj);
    if (proj->ai_style == 192)
        return tr_projectile_ai_style_192(sim, proj);
    if (proj->ai_style == 171)
        return tr_projectile_ai_style_171(sim, proj);
    if (proj->ai_style == 193)
        return tr_projectile_ai_style_193(sim, proj);
    if (proj->ai_style == 195)
        return tr_projectile_ai_style_195(sim, proj);
    if (proj->ai_style == 174)
        return tr_projectile_ai_style_174(sim, proj);
    if (proj->ai_style == 156)
        return tr_projectile_ai_style_156(sim, proj);
    if (proj->ai_style == 158)
        return tr_projectile_ai_style_158(sim, proj);
    if (proj->ai_style == 164)
        return tr_projectile_ai_style_164(sim, proj);
    if (proj->ai_style == 162)
        return tr_projectile_ai_style_162(sim, proj);
    if (proj->ai_style == 168)
        return tr_projectile_ai_style_168(sim, proj);
    if (proj->ai_style == 183)
        return tr_projectile_ai_style_183(sim, proj);
    if (proj->ai_style == 187)
        return tr_projectile_ai_style_187(sim, proj);
    if (proj->ai_style == 190)
        return tr_projectile_ai_style_190(sim, proj);
    if (proj->ai_style == 191)
        return tr_projectile_ai_style_191(sim, proj);
    if (proj->ai_style == 182)
        return tr_projectile_ai_style_182(sim, proj);
    if (proj->ai_style == 165)
        return tr_projectile_ai_style_165(sim, proj);
    if (proj->ai_style == 170)
        return tr_projectile_ai_style_170(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented VanillaAI aiStyle=%d Projectile.cs 16716",
                            (int)proj->ai_style);
}

static int projectile_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.AI -> ProjectileLoader.ProjectileAI. Projectile.cs 16711,
     * ProjectileLoader.cs 142-157. No mods: PreAI is true, VanillaAI runs. */
    return vanilla_ai(sim, proj);
}

static int emit_enchantment_visuals_at(tr_tick_sim_t *sim,
                                       tr_tick_projectile_t *proj,
                                       tr_tick_vec2_t box, int32_t box_w,
                                       int32_t box_h)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int melee;
    int ranged;
    int whip;
    int rc;
    int32_t n;
    tr_tick_vec2_t vel;

    /* CombinedHooks.EmitEnchantmentVisualsAt. CombinedHooks.cs 133-139.
     * TryGetOwner uses Main.player[owner]; owner 255 is the dummy slot and
     * is inactive, so PlayerLoader is skipped. ProjectileLoader is a no-op
     * without GlobalProjectile hooks. */

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented EmitEnchantmentVisualsAt owner=%d Projectile.cs 13543",
                                (int)owner);
    pl = &sim->players[owner];
    /* Isolated projectile-step gold still matches the ignoreErrors
     * `new Projectile()` wipe when DamageType is null. Projectile.cs 13552
     * evaluates melee and throws. in-world tape repairs DamageType so the
     * getter succeeds; enchantment fixtures set frostBurn/magmaStone/
     * meleeEnchant and must run the dust arms. */
    if (!sim->in_world_tick && !pl->frost_burn && !pl->magma_stone
        && pl->melee_enchant <= 0) {
        construct_new(proj);
        return TR_TICK_OK;
    }
    melee = proj_counts_as_melee(proj->type);
    ranged = proj_counts_as_ranged(proj->type);
    whip = proj_type_ok(proj->type) && tr_proj_sets_is_awhip(proj->type);

    /* Projectile.cs 13545-13650 (real Dust.NewDust; off-screen the dummy
     * 6000 takes the writes). */
#define ENCH_DUST(dt, sx, sy, al, sc, bx, by, bw, bh) \
    do { \
        ds = 6000; \
        rc = tr_npc_dust_new(sim, (bx), (by), (bw), (bh), (dt), (sx), (sy), (al), 0, 0, 0, 0, \
                             (sc), &ds); \
        if (rc != TR_TICK_OK) \
            return rc; \
    } while (0)
#define ENCH_OK(expr) do { rc = (expr); if (rc != TR_TICK_OK) return rc; } while (0)
    {
        int32_t ds;
        float dvx = proj->velocity.x * 0.2f + (float)(proj->direction * 3);
        float dvy = proj->velocity.y * 0.2f;

        if (pl->frost_burn && (melee || ranged) && proj->friendly && !proj->hostile
            && !proj->no_enchantments
            && tr_rng_next_max(&sim->main_rand, 2 * (1 + proj->extra_updates), 13545u) == 0) {
            ENCH_DUST(135, dvx, dvy, 100, 2.0f, box.x, box.y, box_w, box_h);
            ENCH_OK(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            ENCH_OK(tr_npc_dust_scale_velocity(sim, ds, 0.7f, 0.7f));
            ENCH_OK(tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.5f));
        }
        if (melee && pl->magma_stone && !proj->no_enchantments
            && tr_rng_next_max(&sim->main_rand, 3, 13552u) != 0) {
            ENCH_DUST(6, proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, 100, 2.0f,
                      box.x - 4.0f, box.y - 4.0f, box_w + 8, box_h + 8);
            if (tr_rng_next_max(&sim->main_rand, 2, 13554u) == 0)
                ENCH_OK(tr_npc_dust_set_f32(sim, ds, "scale", 1.5f));
            ENCH_OK(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            ENCH_OK(tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f));
        }
        if ((!melee && !whip) || pl->melee_enchant <= 0 || proj->no_enchantments)
            return TR_TICK_OK;
        if (pl->melee_enchant == 1 && tr_rng_next_max(&sim->main_rand, 3, 13565u) == 0) {
            ENCH_DUST(171, 0.0f, 0.0f, 100, 1.0f, box.x, box.y, box_w, box_h);
            ENCH_OK(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            ENCH_OK(tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f));
            ENCH_OK(tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f));
        }
        if (pl->melee_enchant == 1) {
            if (tr_rng_next_max(&sim->main_rand, 3, 13573u) == 0) {
                ENCH_DUST(171, 0.0f, 0.0f, 100, 1.0f, box.x, box.y, box_w, box_h);
                ENCH_OK(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                ENCH_OK(tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f));
                ENCH_OK(tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f));
            }
        } else if (pl->melee_enchant == 2 || pl->melee_enchant == 3) {
            if (tr_rng_next_max(&sim->main_rand, 2,
                                pl->melee_enchant == 2 ? 13581u : 13589u) == 0) {
                ENCH_DUST(pl->melee_enchant == 2 ? 75 : 6, dvx, dvy, 100, 2.5f, box.x, box.y,
                          box_w, box_h);
                ENCH_OK(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                ENCH_OK(tr_npc_dust_scale_velocity(sim, ds, 0.7f, 0.7f));
                ENCH_OK(tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.5f));
            }
        } else if (pl->melee_enchant == 4) {
            if (tr_rng_next_max(&sim->main_rand, 2, 13598u) == 0) {
                float vx0 = 0.0f, vy0 = 0.0f;

                ENCH_DUST(57, dvx, dvy, 100, 1.1f, box.x, box.y, box_w, box_h);
                ENCH_OK(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                ENCH_OK(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx0, &vy0));
                ENCH_OK(tr_npc_dust_set_vec2(sim, ds, "velocity", vx0 / 2.0f, vy0 / 2.0f));
            }
        } else if (pl->melee_enchant == 5 || pl->melee_enchant == 6) {
            if (tr_rng_next_max(&sim->main_rand, 2,
                                pl->melee_enchant == 5 ? 13606u : 13614u) == 0) {
                ENCH_DUST(pl->melee_enchant == 5 ? 169 : 135, 0.0f, 0.0f, 100, 1.0f, box.x,
                          box.y, box_w, box_h);
                ENCH_OK(tr_npc_dust_add_velocity(sim, ds, (float)proj->direction, 0.2f));
                ENCH_OK(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            }
        } else if (pl->melee_enchant == 7) {
            vel = proj->velocity;
            {
                float len = vec_len(vel);
                if (len > 4.0f) {
                    float f = 4.0f / len;

                    vel.x *= f;
                    vel.y *= f;
                }
            }
            if (tr_rng_next_max(&sim->main_rand, 20, 13626u) == 0) {
                int32_t num10 = tr_rng_next_range(&sim->main_rand, 139, 143, 13627u);
                float vx0 = 0.0f, vy0 = 0.0f, sc;

                ENCH_DUST(num10, vel.x, vel.y, 0, 1.2f, box.x, box.y, box_w, box_h);
                ENCH_OK(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx0, &vy0));
                n = tr_rng_next_range(&sim->main_rand, -50, 51, 13629u);
                vx0 *= 1.0f + (float)n * 0.01f;
                n = tr_rng_next_range(&sim->main_rand, -50, 51, 13630u);
                vy0 *= 1.0f + (float)n * 0.01f;
                n = tr_rng_next_range(&sim->main_rand, -50, 51, 13631u);
                vx0 += (float)n * 0.05f;
                n = tr_rng_next_range(&sim->main_rand, -50, 51, 13632u);
                vy0 += (float)n * 0.05f;
                ENCH_OK(tr_npc_dust_set_vec2(sim, ds, "velocity", vx0, vy0));
                n = tr_rng_next_range(&sim->main_rand, -30, 31, 13633u);
                sc = 1.0f + (float)n * 0.01f;
                ENCH_OK(tr_npc_dust_scale_mul(sim, ds, sc));
            }
            if (tr_rng_next_max(&sim->main_rand, 40, 13636u) == 0) {
                int32_t gt, slot;
                tr_tick_gore_t *obj;

                gt = tr_rng_next_range(&sim->main_rand, 276, 283, 13637u);
                rc = gore_new(sim, proj->position.x, proj->position.y, vel.x, vel.y, gt, 1.0f,
                              &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                obj = gore_slot_obj(sim, slot);
                n = tr_rng_next_range(&sim->main_rand, -50, 51, 13639u);
                if (obj)
                    obj->velocity[0] *= 1.0f + (float)n * 0.01f;
                n = tr_rng_next_range(&sim->main_rand, -50, 51, 13640u);
                if (obj)
                    obj->velocity[1] *= 1.0f + (float)n * 0.01f;
                n = tr_rng_next_range(&sim->main_rand, -20, 21, 13641u);
                if (obj)
                    obj->scale *= 1.0f + (float)n * 0.01f;
                n = tr_rng_next_range(&sim->main_rand, -50, 51, 13642u);
                gore_add_vel(obj, (float)n * 0.05f, 0.0f);
                n = tr_rng_next_range(&sim->main_rand, -50, 51, 13643u);
                gore_add_vel(obj, 0.0f, (float)n * 0.05f);
            }
        } else if (pl->melee_enchant == 8
                   && tr_rng_next_max(&sim->main_rand, 4, 13646u) == 0) {
            ENCH_DUST(46, 0.0f, 0.0f, 100, 1.0f, box.x, box.y, box_w, box_h);
            ENCH_OK(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            ENCH_OK(tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f));
            ENCH_OK(tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f));
        }
    }
#undef ENCH_DUST
#undef ENCH_OK
    return TR_TICK_OK;
}

static int emit_enchantment_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return emit_enchantment_visuals_at(sim, proj, proj->position, proj->width,
                                       proj->height);
}

static int update_enchantment_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.UpdateEnchantmentVisuals. Projectile.cs 13510-13533. */
    if (proj->npc_proj)
        return TR_TICK_OK;
    if (proj->ai_style == 190 || proj->ai_style == 191) {
        /* Projectile.cs 13518-13523; Utils.CenteredRectangle Utils.cs 559. */
        const float pi = (float)3.14159265358979323846;
        float num;

        for (num = -pi / 4.0f; num <= pi / 4.0f; num += pi / 2.0f) {
            float ang = proj->rotation + num;
            float rx = (float)cos((double)ang);
            float ry = (float)sin((double)ang);
            float cx = proj->position.x + (float)(proj->width / 2)
                + rx * 70.0f * proj->scale;
            float cy = proj->position.y + (float)(proj->height / 2)
                + ry * 70.0f * proj->scale;
            float sz = 60.0f * proj->scale;
            int32_t bx = tr_f32_to_i32(cx - sz / 2.0f);
            int32_t by = tr_f32_to_i32(cy - sz / 2.0f);
            int32_t bw = tr_f32_to_i32(sz);
            int32_t bh = tr_f32_to_i32(sz);
            tr_tick_vec2_t box;
            int rc;

            box.x = (float)bx;
            box.y = (float)by;
            rc = emit_enchantment_visuals_at(sim, proj, box, bw, bh);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (!proj_type_ok(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateEnchantmentVisuals type=%d Projectile.cs 13524",
                                (int)proj->type);
    }
    if (tr_proj_sets_is_awhip(proj->type)) {
        tr_tick_vec2_t pts[64];
        int32_t n;
        int rc;
        tr_tick_vec2_t box;
        rc = tr_projectile_style165_fill_whip_control_points(sim, proj, pts,
                                                             64, &n);
        if (rc != TR_TICK_OK)
            return rc;
        if (n <= 0)
            return TR_TICK_OK;
        box.x = pts[n - 1].x - (float)(proj->width / 2);
        box.y = pts[n - 1].y - (float)(proj->height / 2);
        return emit_enchantment_visuals_at(sim, proj, box, proj->width,
                                           proj->height);
    }
    return emit_enchantment_visuals(sim, proj);
}

static int try_cancel_channel(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* Player.TryCancelChannel. Player.cs 43340-43344. */
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    pl = &sim->players[owner];
    if (pl->channel_shot_cache.projectile_type_expected == proj->type
        && pl->channel_shot_cache.projectile_index_expected == proj->who_am_i)
        pl->channel = 0;
    return TR_TICK_OK;
}

static int hit_tiles_vel(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         tr_tick_vec2_t vel)
{
    /* Collision.HitTiles(position, vel, width, height). Collision.cs 2100-2136.
     * effectOnly KillTile is dust; Dust.NewDust is culled off-screen before RNG.
     * Special KillTile furniture branches before effectOnly fail closed. */
    const tr_world_t *w;
    int32_t num, num2, num3, num4, i, j;
    tr_tick_vec2_t vector;

    w = &sim->ck->world;
    vector.x = proj->position.x + vel.x;
    vector.y = proj->position.y + vel.y;
    num = tr_f32_to_i32(proj->position.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f) + 2;
    num3 = tr_f32_to_i32(proj->position.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            uint16_t t;
            float vx, vy;
            int32_t num5;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            if (w->state[tr_tile_id(w, i, j)].bits & TR_STATE_ACTUATED)
                continue;
            t = tile_type_at(w, i, j);
            if (!tr_tile_sets_main_tile_solid((int32_t)t)
                && !(tr_tile_sets_main_tile_solid_top((int32_t)t)
                     && w->state[tr_tile_id(w, i, j)].frame_y == 0))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num5 = 16;
            if (w->state[tr_tile_id(w, i, j)].bits & TR_STATE_HALF_BLOCK) {
                vy += 8.0f;
                num5 -= 8;
            }
            if (vector.x + (float)proj->width < vx || vector.x > vx + 16.0f
                || vector.y + (float)proj->height < vy
                || vector.y > vy + (float)num5)
                continue;
            if (t == 128 || t == 269 || t == 334 || t == 395 || t == 471
                || t == 520 || t == 470 || t == 475) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HitTiles KillTile type=%d Projectile.cs 55113",
                                        (int)t);
            }
            /* WorldGen.KillTile(i, j, fail: true, effectOnly: true)
             * Collision.cs 2130: breakability check and the dust loop,
             * whose type tables draw genRand even when NewDust culls. */
            {
                int krc = tr_tick_kill_tile_effect_only(sim, i, j);
                if (krc != TR_TICK_OK)
                    return krc;
                w = &sim->ck->world;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_hit_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return hit_tiles_vel(sim, proj, proj->velocity);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

enum {
    TR_DAMAGE_CLASS_MELEE = 2,
    TR_DAMAGE_CLASS_MELEE_NO_SPEED = 3,
    TR_DAMAGE_CLASS_RANGED = 4
};

static int proj_counts_as_melee(int32_t type)
{
    int32_t dc;

    /* Projectile.melee. TML DamageType.CountsAsClass(Melee). */
    if (!proj_type_ok(type) || type >= TR_PROJECTILE_DEFAULTS_COUNT)
        return 0;
    dc = tr_projectile_defaults__damageClass_type_id(type);
    return dc == TR_DAMAGE_CLASS_MELEE || dc == TR_DAMAGE_CLASS_MELEE_NO_SPEED;
}

static int proj_counts_as_ranged(int32_t type)
{
    if (!proj_type_ok(type) || type >= TR_PROJECTILE_DEFAULTS_COUNT)
        return 0;
    return tr_projectile_defaults__damageClass_type_id(type)
        == TR_DAMAGE_CLASS_RANGED;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static float vec_to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    /* center + ...: a zero center turns -0 into +0. */
    r.x = 0.0f + (p.x * c - p.y * s);
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static tr_tick_vec2_t vec_rotated_by_random(tr_tick_sim_t *sim, tr_tick_vec2_t p,
                                            double max_rad, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    return tr_rotated_by_random(sim, p.x, p.y, max_rad, site);
}

static tr_tick_vec2_t next_vector2_square(tr_tick_sim_t *sim, float min, float max,
                                          uint32_t site)
{
    /* Utils.NextVector2Square. Utils.cs 760. */
    float span;
    tr_tick_vec2_t v;

    span = max - min;
    v.x = span * (float)tr_rng_next_double(&sim->main_rand, site) + min;
    v.y = span * (float)tr_rng_next_double(&sim->main_rand, site) + min;
    return v;
}

static int32_t math_sign_f(float v)
{
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
}

static int32_t find_closest_player(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   int32_t width, int32_t height)
{
    /* Player.FindClosest Player.cs 3342-3363. */
    int32_t result = 0;
    int32_t i;
    int32_t n;
    float best = -1.0f;
    float cx = pos.x + (float)(width / 2);
    float cy = pos.y + (float)(height / 2);

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < n && i < 255; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        float d;
        float dy;
        if (!p->active || p->dead)
            continue;
        d = p->position.x + (float)(p->width / 2) - cx;
        if (d < 0.0f)
            d = -d;
        dy = p->position.y + (float)(p->height / 2) - cy;
        if (dy < 0.0f)
            dy = -dy;
        d += dy;
        if (best < 0.0f || d < best) {
            best = d;
            result = i;
        }
    }
    return result;
}

int32_t tr_projectile_find_closest_player(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                          int32_t width, int32_t height)
{
    return find_closest_player(sim, pos, width, height);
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
    if (num >= 0 && num < TR_PROJ_MAX && num < sim->projectile_count
        && sim->projectiles[num].active)
        return num;
    return -1;
}

static void fill_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int can_hit_melee_player(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                const tr_tick_player_t *owner,
                                const tr_tick_player_t *ent)
{
    /* Projectile.CanHitWithMeleeWeapon. Projectile.cs 10146-10154. */
    tr_collision_query_t cq;
    tr_tick_vec2_t pc;
    tr_tick_vec2_t ec;
    tr_tick_vec2_t oc;
    float dx;
    float dy;
    float dist;
    tr_tick_vec2_t a;
    tr_tick_vec2_t b;

    oc = entity_center(owner->position, owner->width, owner->height);
    ec = entity_center(ent->position, ent->width, ent->height);
    pc = entity_center(proj->position, proj->width, proj->height);
    (void)pc;
    dx = proj->position.x + (float)(proj->width / 2) - ec.x;
    dy = proj->position.y + (float)(proj->height / 2) - ec.y;
    dist = (float)sqrt((double)(dx * dx + dy * dy));
    if (dist > proj->owner_hit_check_distance)
        return 0;
    fill_cq(sim, &cq);
    if (tr_collision_can_hit(&cq, owner->position.x, owner->position.y,
                             owner->width, owner->height, ent->position.x,
                             ent->position.y, ent->width, ent->height))
        return 1;
    a.x = oc.x + (float)(owner->direction * owner->width / 2);
    a.y = oc.y + owner->grav_dir * (float)(-owner->height) / 3.0f;
    b.x = ec.x;
    b.y = ec.y + (float)(-ent->height / 3);
    if (tr_collision_can_hit_line(&cq, a.x, a.y, 0, 0, b.x, b.y, 0, 0))
        return 1;
    if (tr_collision_can_hit_line(&cq, a.x, a.y, 0, 0, ec.x, ec.y, 0, 0))
        return 1;
    a.y = oc.y;
    b.y = ec.y + (float)(ent->height / 3);
    return tr_collision_can_hit_line(&cq, a.x, a.y, 0, 0, b.x, b.y, 0, 0) ? 1 : 0;
}

static int proj_is_damage_dodgable(const tr_tick_projectile_t *proj)
{
    /* Projectile.IsDamageDodgable. Projectile.cs 11939-11945. */
    int32_t t = proj->type;
    if (((t >= 871 && t <= 874) || t == 919 || t == 923 || t == 924)
        && proj->damage == 9999)
        return 0;
    return 1;
}

static int star_screen_intersects(const tr_tick_sim_t *sim,
                                  const tr_tick_projectile_t *proj)
{
    float cx;
    float cy;
    float sx;
    float sy;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t hx;
    int32_t hy;

    cx = sim->world.screen_position.x + (float)sim->world.screen_width * 0.5f;
    cy = sim->world.screen_position.y + (float)sim->world.screen_height * 0.5f;
    sx = (float)sim->world.screen_width + 400.0f;
    sy = (float)sim->world.screen_height + 400.0f;
    rx = tr_f32_to_i32(cx - sx / 2.0f);
    ry = tr_f32_to_i32(cy - sy / 2.0f);
    rw = tr_f32_to_i32(sx);
    rh = tr_f32_to_i32(sy);
    hx = tr_f32_to_i32(proj->position.x);
    hy = tr_f32_to_i32(proj->position.y);
    return rect_intersects(hx, hy, proj->width, proj->height, rx, ry, rw, rh);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
}

/* TreeTopsInfo.RandomizeTreeStyleBasedOnWorldPosition / RandomizeTreeStyle.
 * TreeTopsInfo.cs 69-155, called from Projectile.Kill type 868 (Projectile.cs 53423-53425). */
static int kill_868_randomize_tree_tops(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    static const int32_t k_snow_tree_styles[14] = {
        0, 1, 2, 21, 22, 3, 31, 32, 4, 41, 42, 5, 6, 7
    };
    const tr_world_t *w;
    int32_t pt_x, pt_y, area_id = -1;
    uint16_t tile_type;
    tr_ck_field_t *f;
    tr_ck_value_t *vars;
    int32_t old_val, cur_val;

    if (!sim->ck)
        return TR_TICK_OK;
    w = &sim->ck->world;
    pt_x = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2)) / 16.0f);
    pt_y = tr_f32_to_i32((proj->position.y + (float)(proj->height / 2)) / 16.0f) + 1;
    if (!tile_active_at(w, pt_x, pt_y))
        return TR_TICK_OK;
    tile_type = tile_type_at(w, pt_x, pt_y);
    if (tile_type == 70)
        area_id = 11;
    else if (tile_type == 53 && tr_tick_ocean_depths(sim, pt_x, pt_y))
        area_id = 10;
    else if (tile_type == 23)
        area_id = 4;
    else if (tile_type == 199)
        area_id = 8;
    else if (tile_type == 109 || tile_type == 492)
        area_id = 7;
    else if (tile_type == 53)
        area_id = 9;
    else if (tile_type == 147)
        area_id = 6;
    else if (tile_type == 60)
        area_id = 5;
    else if (tile_type == 633)
        area_id = 12;
    else if (tile_type == 2 || tile_type == 477) {
        if (pt_x < sim->world.tree_x[0])
            area_id = 0;
        else if (pt_x < sim->world.tree_x[1])
            area_id = 1;
        else if (pt_x < sim->world.tree_x[2])
            area_id = 2;
        else
            area_id = 3;
    }
    if (area_id < 0)
        return TR_TICK_OK;

    /* TreeTopsInfo.RandomizeTreeStyle. TreeTopsInfo.cs 101-155. */
    f = ck_find_field(&sim->ck->bin_section[0], "WorldGen.TreeTops");
    if (!f || f->value.kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing WorldGen.TreeTops TreeTopsInfo.cs 101");
    vars = ck_obj_field(&f->value, "_variations");
    if (!vars || vars->kind != TR_CK_KIND_ARRAY || vars->n != 13
        || vars->u.seq.items[area_id].kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "bad WorldGen.TreeTops._variations TreeTopsInfo.cs 103");
    old_val = vars->u.seq.items[area_id].u.i32;
    cur_val = old_val;
    while (cur_val == old_val) {
        switch (area_id) {
        case 0: case 1: case 2: case 3:
            cur_val = tr_rng_next_max(&sim->main_rand, 6, 111u);
            break;
        case 4:
            cur_val = tr_rng_next_max(&sim->main_rand, 5, 114u);
            break;
        case 5:
            cur_val = tr_rng_next_max(&sim->main_rand, 6, 117u);
            break;
        case 6:
            cur_val = k_snow_tree_styles[tr_rng_next_max(&sim->main_rand, 14, 120u)];
            break;
        case 7:
            cur_val = tr_rng_next_max(&sim->main_rand, 5, 123u);
            break;
        case 8:
            cur_val = tr_rng_next_max(&sim->main_rand, 6, 126u);
            break;
        case 9:
            cur_val = tr_rng_next_max(&sim->main_rand, 5, 129u);
            break;
        case 10:
            cur_val = tr_rng_next_max(&sim->main_rand, 6, 132u);
            break;
        case 11:
            cur_val = tr_rng_next_max(&sim->main_rand, 4, 135u);
            break;
        case 12:
            cur_val = tr_rng_next_max(&sim->main_rand, 6, 138u);
            break;
        default:
            return TR_TICK_OK;
        }
    }
    vars->u.seq.items[area_id].u.i32 = cur_val;
    return TR_TICK_OK;
}

/* WorldGen.RollRandomForestBGStyle. WorldGen.cs 3876-3895. */
static int32_t worldgen_roll_forest_bg(tr_tick_sim_t *sim)
{
    int32_t num = tr_rng_next_max(&sim->main_rand, 11, 3878u);

    if ((num == 1 || num == 2) && tr_rng_next_max(&sim->main_rand, 2, 3879u) == 0)
        num = tr_rng_next_max(&sim->main_rand, 11, 3880u);
    if (num == 0)
        num = tr_rng_next_max(&sim->main_rand, 11, 3883u);
    if (num == 3 && tr_rng_next_max(&sim->main_rand, 3, 3885u) == 0)
        num = 31;
    if (num == 5 && tr_rng_next_max(&sim->main_rand, 2, 3888u) == 0)
        num = 51;
    if (num == 7 && tr_rng_next_max(&sim->main_rand, 4, 3891u) == 0)
        num = tr_rng_next_range(&sim->main_rand, 71, 74, 3892u);
    return num;
}

/* WorldGen.IsBackgroundConsideredTheSame. WorldGen.cs 3897-3924. */
static int worldgen_bg_same(int32_t old_bg, int32_t new_bg)
{
    switch (old_bg) {
    case 3:
    case 31:
        return new_bg == 3 || new_bg == 31;
    case 5:
    case 51:
        return new_bg == 5 || new_bg == 51;
    case 7:
    case 71:
    case 72:
    case 73:
        return new_bg == 7 || (new_bg >= 71 && new_bg <= 73);
    default:
        return old_bg == new_bg;
    }
}

/* WorldGen.RandomizeBackgroundBasedOnPlayer + BackgroundsCache.UpdateCache.
 * WorldGen.cs 3706-3821, BackgroundChangeFlashInfo.cs 11-39, Projectile.cs 53426-53428. */
static int kill_869_randomize_bg(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    const tr_tick_player_t *pl;
    int32_t old_val, i;
    int32_t vals[13];

    if (proj->owner < 0 || proj->owner >= sim->player_count
        || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "bad owner %d RandomizeBackgroundBasedOnPlayer Projectile.cs 53427",
                                (int)proj->owner);
    pl = &sim->players[proj->owner];
    if ((pl->zone2.value & (1u << 6)) != 0) {
        /* ZoneGlowshroom. WorldGen.cs 3708-3713. */
        old_val = sim->world.world_gen_mushroom_bg;
        while (old_val == sim->world.world_gen_mushroom_bg)
            sim->world.world_gen_mushroom_bg = tr_rng_next_max(&sim->main_rand, 4, 3711u);
    } else if ((pl->zone3.value & (1u << 4)) != 0) {
        /* ZoneUnderworldHeight. WorldGen.cs 3714-3719. */
        old_val = sim->world.world_gen_underworld_bg;
        while (old_val == sim->world.world_gen_underworld_bg)
            sim->world.world_gen_underworld_bg = tr_rng_next_max(&sim->main_rand, 3, 3717u);
    } else if ((pl->zone2.value & (1u << 5)) != 0) {
        /* ZoneDesert. WorldGen.cs 3720-3725. */
        old_val = sim->world.world_gen_desert_bg;
        while (old_val == sim->world.world_gen_desert_bg)
            sim->world.world_gen_desert_bg = tr_rng_next_max(&sim->main_rand, 5, 3723u);
    } else if ((pl->zone1.value & (1u << 2)) != 0) {
        /* ZoneHallow. WorldGen.cs 3726-3731. */
        old_val = sim->world.world_gen_hallow_bg;
        while (old_val == sim->world.world_gen_hallow_bg)
            sim->world.world_gen_hallow_bg = tr_rng_next_max(&sim->main_rand, 5, 3729u);
    } else if ((pl->zone1.value & (1u << 1)) != 0) {
        /* ZoneCorrupt. WorldGen.cs 3732-3737. */
        old_val = sim->world.world_gen_corrupt_bg;
        while (old_val == sim->world.world_gen_corrupt_bg)
            sim->world.world_gen_corrupt_bg = tr_rng_next_max(&sim->main_rand, 5, 3735u);
    } else if ((pl->zone1.value & (1u << 6)) != 0) {
        /* ZoneCrimson. WorldGen.cs 3738-3743. */
        old_val = sim->world.world_gen_crimson_bg;
        while (old_val == sim->world.world_gen_crimson_bg)
            sim->world.world_gen_crimson_bg = tr_rng_next_max(&sim->main_rand, 6, 3741u);
    } else if ((pl->zone1.value & (1u << 4)) != 0) {
        /* ZoneJungle. WorldGen.cs 3744-3749. */
        old_val = sim->world.world_gen_jungle_bg;
        while (old_val == sim->world.world_gen_jungle_bg)
            sim->world.world_gen_jungle_bg = tr_rng_next_max(&sim->main_rand, 6, 3747u);
    } else if ((pl->zone1.value & (1u << 5)) != 0) {
        /* ZoneSnow. WorldGen.cs 3750-3777. */
        old_val = sim->world.world_gen_snow_bg;
        while (old_val == sim->world.world_gen_snow_bg) {
            int32_t s = tr_rng_next_max(&sim->main_rand, 8, 3753u);

            if (s == 2 && tr_rng_next_max(&sim->main_rand, 2, 3754u) == 0)
                s = tr_rng_next_max(&sim->main_rand, 2, 3755u) == 0 ? 21 : 22;
            if (s == 3 && tr_rng_next_max(&sim->main_rand, 2, 3761u) == 0)
                s = tr_rng_next_max(&sim->main_rand, 2, 3762u) == 0 ? 31 : 32;
            if (s == 4 && tr_rng_next_max(&sim->main_rand, 2, 3768u) == 0)
                s = tr_rng_next_max(&sim->main_rand, 2, 3769u) == 0 ? 41 : 42;
            sim->world.world_gen_snow_bg = s;
        }
    } else if ((pl->zone3.value & (1u << 5)) != 0) {
        /* ZoneBeach. WorldGen.cs 3778-3783. */
        old_val = sim->world.world_gen_ocean_bg;
        while (old_val == sim->world.world_gen_ocean_bg)
            sim->world.world_gen_ocean_bg = tr_rng_next_max(&sim->main_rand, 6, 3781u);
    } else {
        /* Forest. WorldGen.cs 3784-3818. */
        int32_t tx = tr_f32_to_i32((pl->position.x + (float)(pl->width / 2)) / 16.0f);

        if (tx < sim->world.tree_x[0]) {
            old_val = sim->world.world_gen_tree_bg1;
            while (worldgen_bg_same(old_val, sim->world.world_gen_tree_bg1))
                sim->world.world_gen_tree_bg1 = worldgen_roll_forest_bg(sim);
        } else if (tx < sim->world.tree_x[1]) {
            old_val = sim->world.world_gen_tree_bg2;
            while (worldgen_bg_same(old_val, sim->world.world_gen_tree_bg2))
                sim->world.world_gen_tree_bg2 = worldgen_roll_forest_bg(sim);
        } else if (tx < sim->world.tree_x[2]) {
            old_val = sim->world.world_gen_tree_bg3;
            while (worldgen_bg_same(old_val, sim->world.world_gen_tree_bg3))
                sim->world.world_gen_tree_bg3 = worldgen_roll_forest_bg(sim);
        } else {
            old_val = sim->world.world_gen_tree_bg4;
            while (worldgen_bg_same(old_val, sim->world.world_gen_tree_bg4))
                sim->world.world_gen_tree_bg4 = worldgen_roll_forest_bg(sim);
        }
    }

    /* WorldGen.BackgroundsCache.UpdateCache(). BackgroundChangeFlashInfo.cs 11-39. */
    if (!sim->ck)
        return TR_TICK_OK;
    {
        tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[0], "WorldGen.BackgroundsCache");
        tr_ck_value_t *vars, *flash;

        if (!f || f->value.kind != TR_CK_KIND_OBJECT)
            return TR_TICK_OK;
        vars = ck_obj_field(&f->value, "_variations");
        flash = ck_obj_field(&f->value, "_flashPower");
        if (!vars || vars->kind != TR_CK_KIND_ARRAY || vars->n != 13
            || !flash || flash->kind != TR_CK_KIND_ARRAY || flash->n != 13)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "bad WorldGen.BackgroundsCache BackgroundChangeFlashInfo.cs 11");
        vals[0] = sim->world.world_gen_tree_bg1;
        vals[1] = sim->world.world_gen_tree_bg2;
        vals[2] = sim->world.world_gen_tree_bg3;
        vals[3] = sim->world.world_gen_tree_bg4;
        vals[4] = sim->world.world_gen_corrupt_bg;
        vals[5] = sim->world.world_gen_jungle_bg;
        vals[6] = sim->world.world_gen_snow_bg;
        vals[7] = sim->world.world_gen_hallow_bg;
        vals[8] = sim->world.world_gen_crimson_bg;
        vals[9] = sim->world.world_gen_desert_bg;
        vals[10] = sim->world.world_gen_ocean_bg;
        vals[11] = sim->world.world_gen_mushroom_bg;
        vals[12] = sim->world.world_gen_underworld_bg;
        for (i = 0; i < 13; i++) {
            int32_t prev = vars->u.seq.items[i].u.i32;

            vars->u.seq.items[i].u.i32 = vals[i];
            if (prev != vals[i] && !sim->world.game_menu)
                flash->u.seq.items[i].u.f32 = 1.0f;
        }
    }
    return TR_TICK_OK;
}

/* Per-call scratch, not sim state: written before every read in the same call
 * (docs/mutable-statics.tsv review, npc-combat lane). */
static _Thread_local int s_trail_pos_only;
/* One trail point of the 686 Kill burst. Projectile.cs 52481-52540.
 * kind 0: three of SelectRandom(6, 55, 158), alpha 200, Red-Gold; kind 1:
 * two of SelectRandom(55), alpha 120; kind 2: one, alpha 80, velocity
 * *0.3 + projectile velocity * 0.5. Kinds 1 and 2 colour Purple-Black. */
static int kill_686_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t idx,
                          int32_t count, int kind, int t711)
{
    static const int32_t k_t0[3] = { 6, 55, 158 };
    tr_tick_vec2_t op;
    int32_t m;
    int rc;

    if (tr_projectile_old_pos_at(sim, proj, idx, &op) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "686 Kill oldPos[%d] Projectile.cs 52482",
                                (int)idx);
    for (m = 0; m < count; m++) {
        int32_t dt, ds = 6000;
        float x = (float)tr_f32_to_i32(op.x), y = (float)tr_f32_to_i32(op.y), t;

        /* 711 gates kinds 1 and 2 on Next(3) != 0. Projectile.cs 51418, 51440. */
        if (t711 && kind != 0 && tr_rng_next_max(&sim->main_rand, 3, 51418u) == 0)
            continue;
        if (kind == 0)
            dt = k_t0[tr_rng_next_max(&sim->main_rand, 3, 52485u)];
        else {
            (void)tr_rng_next_max(&sim->main_rand, 1, 52505u); /* SelectRandom(55). */
            dt = 55;
        }
        rc = tr_npc_dust_new(sim, x, y, proj->width, proj->height, dt, (float)proj->direction,
                             -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_i32(sim, ds, "alpha", kind == 0 ? 200 : kind == 1 ? 120 : 80);
        if (rc == TR_TICK_OK && kind != 2)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.4f, 2.4f);
        if (rc == TR_TICK_OK && kind == 2) {
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.5f,
                                              proj->velocity.y * 0.5f);
        }
        if (rc != TR_TICK_OK)
            return rc;
        t = (float)tr_rng_next_double(&sim->main_rand, 52490u);
        rc = tr_npc_dust_scale_plus(sim, ds, kind == 0 ? t : t * 0.7f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_plus(sim, ds, -0.5f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_npc_dust_get_type(sim, ds) == 55) {
            /* Color.Lerp: (int)MathHelper.Lerp per channel. FNA Color.cs 1716. */
            float a = (float)tr_rng_next_double(&sim->main_rand, 52496u);

            if (a < 0.0f)
                a = 0.0f;
            if (a > 1.0f)
                a = 1.0f;
            if (kind == 0 && t711)
                /* Lerp(Color(128, 0, 180, 128), Gold). Projectile.cs 51406. */
                rc = tr_npc_dust_set_color(sim, ds, "color",
                                           (uint8_t)(int32_t)(128.0f + (255.0f - 128.0f) * a),
                                           (uint8_t)(int32_t)(0.0f + (215.0f - 0.0f) * a),
                                           (uint8_t)(int32_t)(180.0f + (0.0f - 180.0f) * a),
                                           (uint8_t)(int32_t)(128.0f + (255.0f - 128.0f) * a));
            else if (kind == 0)
                rc = tr_npc_dust_set_color(sim, ds, "color", 255,
                                           (uint8_t)(int32_t)(0.0f + (215.0f - 0.0f) * a), 0, 255);
            else {
                uint8_t v = (uint8_t)(int32_t)(128.0f + (0.0f - 128.0f) * a);

                rc = tr_npc_dust_set_color(sim, ds, "color", v, 0, v, 255);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int shift_extra_trail(tr_tick_sim_t *sim, int32_t slot,
                             tr_tick_vec2_t pos9, float rot9, int32_t dir9)
{
    /* TrailingMode 2/0 with TrailCacheLength > 10. Bind cap is 10; extra
     * oldPos/oldRot/oldSpriteDirection slots stay in the checkpoint tree
     * and must shift with the prefix. Projectile.cs 13405-13414. */
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *old_pos;
    tr_ck_value_t *old_rot;
    tr_ck_value_t *old_dir;
    int32_t i;
    int32_t n;

    if (!sim->ck)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (slot < 0 || slot >= f->value.n)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return TR_TICK_OK;
    old_pos = ck_obj_field(obj, "oldPos");
    old_rot = s_trail_pos_only ? NULL : ck_obj_field(obj, "oldRot");
    old_dir = s_trail_pos_only ? NULL : ck_obj_field(obj, "oldSpriteDirection");
    if (!old_pos || (old_pos->kind != TR_CK_KIND_ARRAY && old_pos->kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    n = old_pos->n;
    if (n <= 10)
        return TR_TICK_OK;
    for (i = n - 1; i > 10; i--) {
        if (old_pos->u.seq.items[i].kind == TR_CK_KIND_VEC2
            && old_pos->u.seq.items[i - 1].kind == TR_CK_KIND_VEC2) {
            old_pos->u.seq.items[i].u.vec2.x = old_pos->u.seq.items[i - 1].u.vec2.x;
            old_pos->u.seq.items[i].u.vec2.y = old_pos->u.seq.items[i - 1].u.vec2.y;
        }
        if (old_rot && (old_rot->kind == TR_CK_KIND_ARRAY || old_rot->kind == TR_CK_KIND_LIST)
            && i < old_rot->n
            && old_rot->u.seq.items[i].kind == TR_CK_KIND_F32
            && old_rot->u.seq.items[i - 1].kind == TR_CK_KIND_F32)
            old_rot->u.seq.items[i].u.f32 = old_rot->u.seq.items[i - 1].u.f32;
        if (old_dir && (old_dir->kind == TR_CK_KIND_ARRAY || old_dir->kind == TR_CK_KIND_LIST)
            && i < old_dir->n
            && old_dir->u.seq.items[i].kind == TR_CK_KIND_I32
            && old_dir->u.seq.items[i - 1].kind == TR_CK_KIND_I32)
            old_dir->u.seq.items[i].u.i32 = old_dir->u.seq.items[i - 1].u.i32;
    }
    if (old_pos->u.seq.items[10].kind == TR_CK_KIND_VEC2) {
        old_pos->u.seq.items[10].u.vec2.x = pos9.x;
        old_pos->u.seq.items[10].u.vec2.y = pos9.y;
    }
    if (old_rot && old_rot->n > 10 && old_rot->u.seq.items[10].kind == TR_CK_KIND_F32)
        old_rot->u.seq.items[10].u.f32 = rot9;
    if (old_dir && old_dir->n > 10 && old_dir->u.seq.items[10].kind == TR_CK_KIND_I32)
        old_dir->u.seq.items[10].u.i32 = dir9;
    return TR_TICK_OK;
}

static void gore_mul_scale(tr_tick_gore_t *g, float s)
{
    if (!g)
        return;
    g->scale *= s;

}

/* TrailCacheLength can exceed the harvested bind cap of 10. Shift the
 * unbound tail in the checkpoint tree so store's prefix write matches a
 * full-length oldPos/oldRot/oldSpriteDirection rotate. Projectile.cs 13405. */
static int shift_ck_array_tail(tr_ck_value_t *arr, int32_t bound)
{
    int32_t i;
    if (!arr)
        return -1;
    if (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        return -1;
    if (arr->n <= bound)
        return 0;
    for (i = arr->n - 1; i >= bound; i--)
        arr->u.seq.items[i] = arr->u.seq.items[i - 1];
    return 0;
}

static int shift_extra_proj_trail(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *field;
    const char *names[3] = { "oldPos", "oldRot", "oldSpriteDirection" };
    int i;

    if (!sim || !sim->ck || slot < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "trail tail has no sim");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile missing for trail tail Projectile.cs 13439");
    arr = &f->value;
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || slot >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile slot for trail tail Projectile.cs 13439");
    obj = &arr->u.seq.items[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile[%d] not an object Projectile.cs 13439",
                                (int)slot);
    for (i = 0; i < 3; i++) {
        field = ck_obj_field(obj, names[i]);
        if (!field)
            continue;
        /* Bound 11: extra[11..] copy extra-to-extra. extra[10] is filled
         * from sim.old_*[9] so a second extraUpdates pass does not reread
         * a stale checkpoint prefix. Projectile.cs 13439. */
        if (shift_ck_array_tail(field, 11) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.projectile[%d].%s trail tail Projectile.cs 13439",
                                    (int)slot, names[i]);
    }
    return TR_TICK_OK;
}

static int link_extra_proj_trail_from_sim(tr_tick_sim_t *sim, int32_t slot,
                                          const tr_tick_projectile_t *proj)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *field;
    tr_ck_value_t *v;

    if (!sim || !sim->ck || !proj || slot < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "trail link has no sim");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile missing for trail link Projectile.cs 13439");
    arr = &f->value;
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || slot >= arr->n)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return TR_TICK_OK;
    field = ck_obj_field(obj, "oldPos");
    if (field && (field->kind == TR_CK_KIND_ARRAY || field->kind == TR_CK_KIND_LIST)
        && field->n > 10) {
        v = &field->u.seq.items[10];
        if (v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x = proj->old_pos[9].x;
            v->u.vec2.y = proj->old_pos[9].y;
        }
    }
    field = ck_obj_field(obj, "oldRot");
    if (field && (field->kind == TR_CK_KIND_ARRAY || field->kind == TR_CK_KIND_LIST)
        && field->n > 10) {
        v = &field->u.seq.items[10];
        if (v->kind == TR_CK_KIND_F32)
            v->u.f32 = proj->old_rot[9];
    }
    field = ck_obj_field(obj, "oldSpriteDirection");
    if (field && (field->kind == TR_CK_KIND_ARRAY || field->kind == TR_CK_KIND_LIST)
        && field->n > 10) {
        v = &field->u.seq.items[10];
        if (v->kind == TR_CK_KIND_I32)
            v->u.i32 = proj->old_sprite_direction[9];
    }
    return TR_TICK_OK;
}

static int add_extra_proj_trail_pos(tr_tick_sim_t *sim, int32_t slot,
                                    float dx, float dy)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *field;
    int32_t i;

    /* TrailingMode 4 player-follow add on unbound oldPos[10..]. Projectile.cs 13445. */
    if (dx == 0.0f && dy == 0.0f)
        return TR_TICK_OK;
    if (!sim || !sim->ck || slot < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "trail add has no sim");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile missing for trail add Projectile.cs 13445");
    arr = &f->value;
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || slot >= arr->n)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return TR_TICK_OK;
    field = ck_obj_field(obj, "oldPos");
    if (!field
        || (field->kind != TR_CK_KIND_ARRAY && field->kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    for (i = 10; i < field->n; i++) {
        tr_ck_value_t *v = &field->u.seq.items[i];
        if (v->kind != TR_CK_KIND_VEC2)
            continue;
        if (v->u.vec2.x == 0.0f && v->u.vec2.y == 0.0f)
            continue;
        v->u.vec2.x += dx;
        v->u.vec2.y += dy;
    }
    return TR_TICK_OK;
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                            uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    tr_tick_vec2_t v;

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    v.x = (float)cos(rad) * hw * mag;
    v.y = (float)sin(rad) * hh * mag;
    return v;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot)
{
    tr_tick_gore_t *g;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore. Gore.cs 1092-1151. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (out_slot)
        *out_slot = 600;
    if (tr_tick_cosmetic_server(sim)) /* Gore.cs 1094; abort tapes, oracle 0123 */
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    num = 600;
    for (i = 0; i < 600; i++) {
        /* First inactive slot, read from the typed sim->gores pool. */
        if (!sim->gores[i].active) {
            num = i;
            break;
        }
    }
    if (out_slot)
        *out_slot = num;
    if (num == 600)
        return TR_TICK_OK;
    g = &sim->gores[num];
    g->frame_padding_x = 2;
    g->frame_padding_y = 2;
    g->frame_column_count = 1;
    g->frame_row_count = 1;
    g->frame_current_column = 0;
    g->frame_current_row = 0;
    g->frame_counter = 0;
    g->behind_tiles = 0;
    g->light = 0.0f;
    g->position[0] = x;
    g->position[1] = y;
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    g->velocity[0] = vx;
    g->velocity[1] = vy;
    g->type = type;
    g->active = 1;
    g->alpha = 0;
    g->rotation = 0.0f;
    g->scale = scale;
    if (sim->world.gore_gore_time == 0 || type == 11 || type == 12
        || type == 13 || type == 16 || type == 17 || type == 61
        || type == 62 || type == 63 || type == 99 || type == 220
        || type == 221 || type == 222 || type == 435 || type == 436
        || type == 437 || (type >= 861 && type <= 862)) {
        g->sticky = 0;
    } else if (type >= 375 && type <= 377) {
        g->sticky = 0;
        g->alpha = 100;
    } else {
        g->sticky = 1;
        g->time_left = sim->world.gore_gore_time;
    }
    return TR_TICK_OK;
}

static tr_tick_gore_t *gore_slot_obj(tr_tick_sim_t *sim, int32_t slot)
{
    /* Main.gore[slot] in the typed pool (600 is the shared dummy). */
    return tr_tick_gore_slot(sim, slot);
}

static void gore_add_vel(tr_tick_gore_t *g, float dx, float dy)
{
    if (!g)
        return;
    g->velocity[0] += dx;
    g->velocity[1] += dy;
}

static void gore_mul_vel(tr_tick_gore_t *g, float s)
{
    if (!g)
        return;
    g->velocity[0] *= s;
    g->velocity[1] *= s;
}


int tr_projectile_dust_dummy_no_gravity(tr_tick_sim_t *sim)
{
    tr_tick_dust_t *slot;

    /* Culled Dust.NewDust returns 6000; callers still write noGravity. */
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    slot = tr_npc_dust_obj(sim, 6000);
    if (!slot)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for culled NewDust Dust.cs 165");
    slot->no_gravity = 1;
    return TR_TICK_OK;
}

static int item_new_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                         int32_t width, int32_t height, int32_t type,
                         int32_t stack, int clear_grab)
{
    int32_t slot = 0;
    int rc;

    /* Item.NewItem is owned by item_new.c. clear_grab is the local
     * HighlightNewItems / noGrabDelay arm from Projectile.Kill drops. */
    rc = tr_item_new_item(sim, x, y, width, height, type, stack, 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_ITEM_CAP)
        return TR_TICK_OK;
    if (clear_grab == 0)
        sim->items[slot].new_and_shiny = 0;
    else if (clear_grab == 1)
        sim->items[slot].no_grab_delay = 0;
    return TR_TICK_OK;
}

static int style35_kill_drop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t coil;
    int32_t leftover;
    int32_t x;
    int32_t y;
    int32_t stack;

    /* Projectile.cs 57315-57356. */
    coil = 0;
    leftover = 0;
    if (proj->type == 171) {
        coil = 985;
        leftover = 965;
    } else if (proj->type == 475) {
        coil = 3005;
        leftover = 2996;
    } else if (proj->type == 505) {
        coil = 3079;
        leftover = 3077;
    } else if (proj->type == 506) {
        coil = 3080;
        leftover = 3078;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill drop type=%d Projectile.cs 57315",
                                (int)proj->type);
    }
    x = tr_f32_to_i32(proj->position.x);
    y = tr_f32_to_i32(proj->position.y);
    if (proj->ai[1] == 0.0f)
        return item_new_item(sim, x, y, proj->width, proj->height, coil, 1, 1);
    if (proj->ai[1] < 10.0f) {
        stack = tr_f32_to_i32(10.0f - proj->ai[1]);
        if (stack < 1)
            stack = 1;
        return item_new_item(sim, x, y, proj->width, proj->height, leftover,
                             stack, 1);
    }
    return TR_TICK_OK;
}

/* Dust.NewDustPerfect(center, 278, UnitY.RotatedBy(turns * 2pi +
 * NextFloat * 0.5) * (mag0 + NextFloat * span), 150, color).noGravity = true
 * (Projectile.cs 54839-54845, Dust.cs 98-105). The velocity arguments draw
 * before NewDust. */
static int star_dust_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t center, float turns,
                             float mag0, float span, uint8_t cr, uint8_t cg, uint8_t cb,
                             uint8_t ca, uint32_t site)
{
    float ang = turns * ((float)3.14159265358979323846 * 2.0f) + rng_next_float(sim, site) * 0.5f;
    float mag = mag0 + rng_next_float(sim, site) * span;
    float c = (float)cos((double)ang);
    float sn = (float)sin((double)ang);
    int32_t slot = 6000;
    int rc = tr_npc_dust_new(sim, center.x, center.y, 0, 0, 278, 0.0f, 0.0f, 150, cr, cg, cb,
                             ca, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_set_vec2(sim, slot, "position", center.x, center.y);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_set_vec2(sim, slot, "velocity", -sn * mag, c * mag);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_dust_set_bool(sim, slot, "noGravity", 1);
}

static int kill_star_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int i;
    int rc;
    float f;

    /* Projectile.cs 54826-54884. Sound skipped under dedServ. */
    if (proj->type == 12 || proj->type == 955) {
        /* Projectile.cs 54828-54852: real dust and gore (on-screen dust
         * is live in client-faithful full mode). */
        tr_tick_vec2_t center;
        uint8_t cr = 100, cg = 149, cb = 237, ca = 255; /* Color.CornflowerBlue */
        int32_t dslot;

        if (sim->world.tenth_anniversary_world) {
            cr = 255; cg = 105; cb = 180; ca = 255 / 2; /* HotPink, A /= 2 */
        }
        for (i = 0; i < 7; i++) {
            dslot = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 150, 0, 0, 0, 0, 0.8f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        center.x = proj->position.x + (float)(proj->width / 2);
        center.y = proj->position.y + (float)(proj->height / 2);
        for (f = 0.0f; f < 1.0f; f += 0.125f) {
            rc = star_dust_perfect(sim, center, f, 4.0f, 4.0f, cr, cg, cb, ca, 54840u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (f = 0.0f; f < 1.0f; f += 0.25f) {
            rc = star_dust_perfect(sim, center, f, 2.0f, 3.0f, 255, 215, 0, 255, 54844u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (star_screen_intersects(sim, proj)) {
            static const int32_t k_gore[8] = { 16, 17, 17, 17, 17, 17, 17, 17 };
            float len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                             + proj->velocity.y * proj->velocity.y));
            for (i = 0; i < 7; i++) {
                /* NextVector2CircularEdge(0.5, 0.5) * velocity.Length()
                 * (Utils.cs 762-764), then SelectRandom, then NewGore. */
                float ang = 6.2831855f * rng_next_float(sim, 54850u);
                float gvx = (float)cos((double)ang) * 0.5f * len;
                float gvy = (float)sin((double)ang) * 0.5f * len;
                int32_t gt = k_gore[tr_rng_next_max(&sim->main_rand, 8, 54850u)];
                /* combat.c NewGore carries the 16/17 star-gore setup
                 * (light, alpha, scale) that the local gore_new lacks. */
                rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y, gvx, gvy, gt,
                                     1.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (proj->type == 9 || proj->type == 503) {
        /* Projectile.cs 54855-54874. 503: 40 dust, 2 gore, velocity /= 2f
         * (FNA multiplies by 1 / 2f), gore type 16 after the Next(16, 18). */
        int32_t ndust = proj->type == 503 ? 40 : 10;
        int32_t ngore = proj->type == 503 ? 2 : 3;

        if (proj->type == 503) {
            proj->velocity.x *= 1.0f / 2.0f;
            proj->velocity.y *= 1.0f / 2.0f;
        }
        for (i = 0; i < ndust; i++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 150, 0, 0, 0, 0, 1.2f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < ngore; i++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 16, 18, 54868u);

            if (proj->type == 503)
                gt = 16;

            rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                 proj->velocity.x * 0.05f, proj->velocity.y * 0.05f, gt, 1.0f,
                                 NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int scarab_rotate_dust_vel(tr_tick_sim_t *sim, int32_t ds, double rad)
{
    /* dust.velocity = dust.velocity.RotatedBy(num938). Utils.cs 966-975. */
    float vx = 0.0f, vy = 0.0f, c = (float)cos(rad), sn = (float)sin(rad);
    int rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);

    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f + (vx * c - vy * sn),
                                0.0f + (vx * sn + vy * c));
}

/* DelegateMethods.SpreadWater / SpreadLava / SpreadHoney / SpreadDry
 * (DelegateMethods.cs 399-487) driven by Utils.PlotTileArea (Utils.cs
 * 1376-1416) from Kill_DirtAndFluidProjectiles_RunDelegateMethodPushUpFor-
 * HalfBricks (Projectile.cs 50637-50651). */
typedef struct {
    float ox, oy, size;
    int kind; /* 0 water, 1 lava, 2 honey, 3 dry */
    int rc;
} fluid_ctx_t;

static int32_t fluid_dust_water(const tr_tick_sim_t *sim)
{
    /* Dust.dustWater Dust.cs 375-404 (no modded water styles). */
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

static int fluid_tile_blocks(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* tile.nactive() && tileSolid && !tileSolidTop. */
    const tr_world_t *w = &sim->ck->world;
    size_t id = tr_tile_id(w, x, y);
    uint32_t bits = w->state[id].bits;
    int32_t t = (int32_t)w->tile_type[id];

    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0 && t < 699
        && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t];
}

static int fluid_place_liquid(tr_tick_sim_t *sim, int32_t x, int32_t y, uint8_t ltype, int *placed)
{
    /* WorldGen.PlaceLiquid(x, y, type, 255). WorldGen.cs 1070-1110: the
     * merge arm (another liquid present) is fail-closed. */
    tr_world_t *w = &sim->ck->world;
    size_t id;
    uint8_t b, amount = 255;

    *placed = 0;
    if (x < 0 || y < 0 || x >= sim->world.max_tiles_x || y >= sim->world.max_tiles_y)
        return TR_TICK_OK;
    if (fluid_tile_blocks(sim, x, y))
        return TR_TICK_OK;
    id = tr_tile_id(w, x, y);
    b = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
    if (w->liquid[id].amount != 0 && ltype != b) {
        /* Merge arm, WorldGen.cs 1092-1107, with Liquid.GetLiquidMergeTypes
         * (Liquid.cs 1091-1158); the merge tile is never 0. */
        int32_t mt = 56;
        int placed_tile = 0, rc;

        if (ltype != 0 && b == 0)
            mt = ltype == 1 ? 56 : ltype == 2 ? 229 : ltype == 3 ? 659 : mt;
        if (ltype != 1 && b == 1)
            mt = ltype == 0 ? 56 : ltype == 2 ? 230 : ltype == 3 ? 659 : mt;
        if (ltype != 2 && b == 2)
            mt = ltype == 0 ? 229 : ltype == 1 ? 230 : ltype == 3 ? 659 : mt;
        if (ltype != 3 && b == 3)
            mt = 659;
        w->liquid[id].amount = 0;
        w->liquid[id].flags = (uint8_t)(w->liquid[id].flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
        rc = tr_tick_place_tile_result(sim, x, y, mt, 1, 0, -1, 0, &placed_tile);
        if (rc != TR_TICK_OK)
            return rc;
        *placed = 1;
        return tr_world_square_tile_frame(sim, x, y);
    }
    w->liquid[id].flags = (uint8_t)((w->liquid[id].flags & (uint8_t)~TR_LIQUID_TYPE_MASK) | ltype);
    if ((int32_t)amount + (int32_t)w->liquid[id].amount > 255)
        amount = (uint8_t)(255 - w->liquid[id].amount);
    w->liquid[id].amount = (uint8_t)(w->liquid[id].amount + amount);
    *placed = 1;
    return tr_world_square_tile_frame(sim, x, y);
}

static int fluid_empty_liquid(tr_tick_sim_t *sim, int32_t x, int32_t y, int *emptied)
{
    /* WorldGen.EmptyLiquid. WorldGen.cs 1047-1068. */
    tr_world_t *w = &sim->ck->world;
    size_t id;
    int rc;

    *emptied = 0;
    if (x < 0 || y < 0 || x >= sim->world.max_tiles_x || y >= sim->world.max_tiles_y)
        return TR_TICK_OK;
    if (fluid_tile_blocks(sim, x, y))
        return TR_TICK_OK;
    id = tr_tile_id(w, x, y);
    /* Tile.Clear(TileDataType.Liquid) Tile.cs 617-660: amount and the
     * liquid type bits. */
    w->liquid[id].amount = 0;
    w->liquid[id].flags = 0;
    *emptied = 1;
    rc = tr_tick_square_tile_frame_reset(sim, x, y, 0);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_liquid_add_water(sim, x, y);
}

static int dirt_tile_type(tr_tick_sim_t *sim, int32_t x, int32_t y, uint32_t *bits)
{
    const tr_world_t *w = &sim->ck->world;
    size_t id = tr_tile_id(w, x, y);

    *bits = w->state[id].bits;
    return (int32_t)w->tile_type[id];
}

static int dirt_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51934; out of range throws
     * and the catch returns false. */
    uint32_t bits;
    int32_t t;

    if (x < 0 || y < 0 || x >= sim->world.max_tiles_x || y >= sim->world.max_tiles_y)
        return 0;
    t = dirt_tile_type(sim, x, y, &bits);
    return (bits & TR_STATE_ACTIVE) != 0 && t < 699 && sim->world.tile_solid[t]
        && !sim->world.tile_solid_top[t] && (bits & (UINT32_C(1) << 24)) == 0
        && ((bits >> 25) & 7u) == 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static int dirt_plot(tr_tick_sim_t *sim, fluid_ctx_t *c, int32_t x, int32_t y)
{
    /* DelegateMethods.SpreadDirt. DelegateMethods.cs 325-385. */
    float dx = c->ox - (float)x, dy = c->oy - (float)y;
    uint32_t bits;
    int32_t t, i, j, k, l, m;
    int placed = 0;

    if ((float)sqrt((double)(dx * dx + dy * dy)) > c->size)
        return 0;
    /* WorldGen.TryKillingReplaceableTile(x, y, 0). WorldGen.cs 42815-42840.
     * tileAlch[0] is false, so only the tile-below test decides. */
    if (x >= 2 && y >= 2 && x < sim->world.max_tiles_x - 2 && y < sim->world.max_tiles_y - 2) {
        t = dirt_tile_type(sim, x, y, &bits);
        if ((bits & TR_STATE_ACTIVE) != 0
            && (tr_tile_sets_main_tile_cut(t) || tr_tile_sets_breakable_when_placing(t)
                || (t >= 373 && t <= 375) || t == 461)
            && t != 0) {
            uint32_t bb;
            int32_t tb = dirt_tile_type(sim, x, y + 1, &bb);

            if (tb != 78 && tb != 380 && tb != 579) {
                c->rc = tr_tick_kill_tile(sim, x, y);
                if (c->rc != TR_TICK_OK)
                    return -1;
            }
        }
    }
    c->rc = tr_tick_place_tile_result(sim, x, y, 0, 0, 0, -1, 0, &placed);
    if (c->rc != TR_TICK_OK)
        return -1;
    if (!placed) {
        /* DelegateMethods.cs 386-396: the stored type decides, active or
         * not (air keeps type 0, which is solid, so the spread stops). */
        t = dirt_tile_type(sim, x, y, &bits);
        if (t < 699 && sim->world.tile_solid[t] && !tr_tile_sets_platforms(t))
            return t == 380;
        return 1;
    }
    for (i = 0; i < 3; i++) {
        int32_t ds = 6000;
        float vx = 0.0f, vy = 0.0f;

        c->rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, 0, 0.0f, 0.0f,
                                100, 0, 0, 0, 0, 2.2f, &ds);
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 4.0f, (vy - 1.2f) * 4.0f);
        if (c->rc != TR_TICK_OK)
            return -1;
        ds = 6000;
        c->rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, 0, 0.0f, 0.0f,
                                100, 0, 0, 0, 0, 1.3f, &ds);
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 2.0f, (vy - 1.2f) * 2.0f);
        if (c->rc != TR_TICK_OK)
            return -1;
    }
    t = dirt_tile_type(sim, x, y + 1, &bits);
    if (!tr_tile_sets_platforms(t)
        && ((((bits >> 25) & 7u) == 1 || ((bits >> 25) & 7u) == 2)
            || (bits & (UINT32_C(1) << 24)) != 0)) {
        c->rc = tr_tick_slope_tile(sim, x, y + 1);
        if (c->rc != TR_TICK_OK)
            return -1;
    }
    t = dirt_tile_type(sim, x, y - 1, &bits);
    if (!tr_tile_sets_platforms(t)
        && (((bits >> 25) & 7u) == 3 || ((bits >> 25) & 7u) == 4)) {
        c->rc = tr_tick_slope_tile(sim, x, y - 1);
        if (c->rc != TR_TICK_OK)
            return -1;
    }
    for (j = x - 1; j <= x + 1; j++) {
        for (k = y - 1; k <= y + 1; k++) {
            int flag = 1;

            t = dirt_tile_type(sim, j, k, &bits);
            if ((bits & TR_STATE_ACTIVE) == 0 || t == 0
                || (t != 2 && t != 23 && t != 60 && t != 70 && t != 109 && t != 199 && t != 477
                    && t != 492))
                continue;
            for (l = j - 1; l <= j + 1; l++)
                for (m = k - 1; m <= k + 1; m++)
                    if (!dirt_solid_tile(sim, l, m))
                        flag = 0;
            if (flag) {
                c->rc = tr_tick_kill_tile_fail(sim, j, k);
                if (c->rc != TR_TICK_OK)
                    return -1;
            }
        }
    }
    return 1;
}

static int fluid_plot(tr_tick_sim_t *sim, void *vctx, int32_t x, int32_t y)
{
    fluid_ctx_t *c = (fluid_ctx_t *)vctx;

    if (c->kind == 4)
        return dirt_plot(sim, c, x, y);
    float dx = c->ox - (float)x, dy = c->oy - (float)y;
    int done = 0, i;
    int32_t dt;

    if ((float)sqrt((double)(dx * dx + dy * dy)) > c->size)
        return 0;
    if (c->kind == 3)
        c->rc = fluid_empty_liquid(sim, x, y, &done);
    else
        c->rc = fluid_place_liquid(sim, x, y, (uint8_t)(c->kind == 0 ? 0 : c->kind == 1 ? 1 : 2),
                                   &done);
    if (c->rc != TR_TICK_OK)
        return -1;
    if (!done)
        return 0;
    dt = c->kind == 0 ? fluid_dust_water(sim) : c->kind == 1 ? 35 : c->kind == 2 ? 152 : 31;
    for (i = 0; i < 3; i++) {
        int32_t ds = 6000;
        float vx = 0.0f, vy = 0.0f;
        float s1 = c->kind == 1 || c->kind == 3 ? 1.2f : 2.2f;
        float s2 = c->kind == 1 || c->kind == 3 ? 0.8f : 1.3f;

        c->rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, dt, 0.0f, 0.0f,
                                100, 0, 0, 0, 0, s1, &ds);
        if (c->rc == TR_TICK_OK && (c->kind == 0 || c->kind == 3))
            c->rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (c->kind == 0 || c->kind == 2)
            vy -= 1.2f;
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 7.0f, vy * 7.0f);
        if (c->rc != TR_TICK_OK)
            return -1;
        ds = 6000;
        c->rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, dt, 0.0f, 0.0f,
                                100, 0, 0, 0, 0, s2, &ds);
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (c->kind == 0 || c->kind == 2)
            vy -= 1.2f;
        if (c->rc == TR_TICK_OK)
            c->rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 4.0f, vy * 4.0f);
        if (c->rc != TR_TICK_OK)
            return -1;
    }
    return 1;
}

static int plot_tile_area(tr_tick_sim_t *sim, int32_t x, int32_t y, tr_tile_plot_fn fn,
                          void *ctx)
{
    /* Utils.PlotTileArea. Utils.cs 1376-1416: breadth-first in list order,
     * duplicates kept (a point queued twice is plotted twice); the visited
     * set is a 128x128 window around the start. */
    enum { CAP = 8192, WIN = 128 };
    static _Thread_local int32_t cur_x[CAP], cur_y[CAP], nxt_x[CAP], nxt_y[CAP];
    static _Thread_local uint8_t seen[WIN][WIN];
    int32_t ncur, nnxt = 0, k;

    if (x < 0 || y < 0 || x >= sim->world.max_tiles_x || y >= sim->world.max_tiles_y)
        return TR_TICK_OK;
    memset(seen, 0, sizeof(seen));
    nxt_x[0] = x;
    nxt_y[0] = y;
    nnxt = 1;
    while (nnxt > 0) {
        ncur = nnxt;
        memcpy(cur_x, nxt_x, sizeof(int32_t) * (size_t)ncur);
        memcpy(cur_y, nxt_y, sizeof(int32_t) * (size_t)ncur);
        nnxt = 0;
        for (k = 0; k < ncur; k++) {
            int32_t px = cur_x[k], py = cur_y[k];
            int32_t wx = px - x + WIN / 2, wy = py - y + WIN / 2;
            int pr, q;

            if (px < 1 || py < 1 || px >= sim->world.max_tiles_x - 1
                || py >= sim->world.max_tiles_y - 1)
                continue;
            if (wx < 0 || wy < 0 || wx >= WIN || wy >= WIN)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "PlotTileArea outside its window");
            seen[wx][wy] = 1;
            pr = fn(sim, ctx, px, py);
            if (pr < 0)
                return TR_TICK_ERR_STATE;
            if (pr == 0)
                continue;
            for (q = 0; q < 4; q++) {
                static const int32_t ox[4] = { -1, 1, 0, 0 }, oy[4] = { 0, 0, -1, 1 };
                int32_t nx = px + ox[q], ny = py + oy[q];
                int32_t ex = nx - x + WIN / 2, ey = ny - y + WIN / 2;

                if (ex >= 0 && ey >= 0 && ex < WIN && ey < WIN && seen[ex][ey])
                    continue;
                if (nnxt >= CAP)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "PlotTileArea queue overflow");
                nxt_x[nnxt] = nx;
                nxt_y[nnxt] = ny;
                nnxt++;
            }
        }
    }
    return TR_TICK_OK;
}

static int kill_fluid_spread(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float size,
                             int kind)
{
    /* Kill_DirtAndFluidProjectiles_RunDelegateMethodPushUpForHalfBricks.
     * Projectile.cs 50637-50651; netMode != 1. */
    const tr_world_t *w = &sim->ck->world;
    int32_t px = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) >> 4;
    int32_t py = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) >> 4;
    fluid_ctx_t c;
    int rc;

    if (px >= 0 && py >= 0 && px < sim->world.max_tiles_x && py < sim->world.max_tiles_y) {
        uint32_t bits = w->state[tr_tile_id(w, px, py)].bits;

        if ((bits & TR_STATE_ACTIVE) != 0 && (bits & (UINT32_C(1) << 24)) != 0 && py - 1 >= 0
            && !fluid_tile_blocks(sim, px, py - 1))
            py--;
    }
    c.ox = (float)px;
    c.oy = (float)py;
    c.size = size;
    c.kind = kind;
    c.rc = TR_TICK_OK;
    rc = plot_tile_area(sim, px, py, fluid_plot, &c);
    if (rc != TR_TICK_OK)
        return c.rc != TR_TICK_OK ? c.rc : rc;
    return TR_TICK_OK;
}

static void v2_normalize(float *x, float *y)
{
    /* FNA Vector2.Normalize: multiply by 1 / length (NaN for zero). */
    float inv = 1.0f / (float)sqrt((double)(*x * *x + *y * *y));

    *x *= inv;
    *y *= inv;
}

static int kill_483(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Seedler Nut. Projectile.cs 52866-52964. Sound skipped. */
    int32_t k;
    int rc;
    int32_t ds;
    int32_t gs = 600;
    int32_t gt;
    float gx, gy;

    if (proj->owner == sim->world.my_player) {
        int32_t num307 = tr_rng_next_range(&sim->main_rand, 4, 8, 52869u);
        int32_t arr[8];
        int32_t num308 = 0;
        int32_t n = sim->npc_count < 200 ? sim->npc_count : 200;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float v37x = -1.0f, v37y = -1.0f;
        size_t pk = (size_t)(proj - sim->projectiles);
        tr_collision_query_t cq;

        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        for (k = 0; k < n; k++) {
            const tr_tick_npc_t *o = &sim->npcs[k];
            float ox, oy, d;

            /* CanBeChasedBy(this, ignoreDontTakeDamage: true). NPC.cs 73489. */
            if (!(o->active && o->chaseable && o->life_max > 5 && !o->friendly && !o->immortal))
                continue;
            ox = o->position.x + (float)(o->width / 2);
            oy = o->position.y + (float)(o->height / 2);
            d = (float)sqrt((double)((cx - ox) * (cx - ox) + (cy - oy) * (cy - oy)));
            if (!(d > 2000.0f)
                && tr_collision_can_hit_line(&cq, proj->position.x, proj->position.y,
                                             proj->width, proj->height, o->position.x,
                                             o->position.y, o->width, o->height)) {
                arr[num308++] = k;
                if (num308 == num307)
                    break;
            }
        }
        if (num308 > 1) {
            for (k = 0; k < 100; k++) {
                int32_t a = tr_rng_next_max(&sim->main_rand, num308, 52887u);
                int32_t b = a;
                int32_t t;

                do
                    b = tr_rng_next_max(&sim->main_rand, num308, 52889u);
                while (b == a);
                t = arr[a];
                arr[a] = arr[b];
                arr[b] = t;
            }
        }
        for (k = 0; k < num308; k++) {
            const tr_tick_npc_t *o = &sim->npcs[arr[k]];
            float vx = o->position.x + (float)(o->width / 2) - cx;
            float vy = o->position.y + (float)(o->height / 2) - cy;

            v2_normalize(&vx, &vy);
            v37x += vx;
            v37y += vy;
        }
        v2_normalize(&v37x, &v37y);
        for (k = 0; k < num307; k++) {
            float num317 = (float)tr_rng_next_range(&sim->main_rand, 8, 15, 52907u);
            float vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52908u);
            float vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52908u);
            int32_t ps = -1;

            v2_normalize(&vx, &vy);
            if (num308 > 0) {
                vx += v37x;
                vy += v37y;
                v2_normalize(&vx, &vy);
            }
            vx *= num317;
            vy *= num317;
            if (num308 > 0) {
                const tr_tick_npc_t *o;

                num308--;
                o = &sim->npcs[arr[num308]];
                vx = o->position.x + (float)(o->width / 2) - cx;
                vy = o->position.y + (float)(o->height / 2) - cy;
                v2_normalize(&vx, &vy);
                vx *= num317;
                vy *= num317;
            }
            rc = tr_projectile_new(sim, cx, cy, vx, vy, 484, (int32_t)((double)proj->damage * 0.7),
                                   proj->knock_back * 0.7f, proj->owner, 0.0f, 0.0f, 0.0f, &ps);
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
    for (k = 0; k < 20; k++) {
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             78, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 4.0f, 4.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 7; k++) {
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.9f, 0.9f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 3; k++) {
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    gt = tr_rng_next_range(&sim->main_rand, 61, 64, 52951u);
    rc = tr_npc_gore_new_slot(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &gs);
    if (rc == TR_TICK_OK)
        rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
    if (rc != TR_TICK_OK)
        return rc;
    gx *= 0.3f;
    gy *= 0.3f;
    gx += (float)tr_rng_next_range(&sim->main_rand, -1, 2, 52954u);
    gy += (float)tr_rng_next_range(&sim->main_rand, -1, 2, 52955u);
    rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gx, gy);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->owner == sim->world.my_player) {
        /* Projectile.cs 52956-52963: width += 100 but height++ only. */
        proj->position.x -= 50.0f;
        proj->position.y -= 50.0f;
        proj->width += 100;
        proj->height++;
        proj->penetrate = -1;
        rc = tr_projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_fluid_rocket(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int kind)
{
    /* Liquid / dry rockets and bombs. Projectile.cs 56004-56169. Sound
     * skipped. kind 0 water (784-786, 805, 903), 1 lava (787-789, 806, 904),
     * 2 honey (790-792, 807, 905), 3 dry (799-801, 810, 906). */
    static const float k_s[4][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } };
    int32_t dt = kind == 0 ? fluid_dust_water(sim) : kind == 1 ? 35 : kind == 2 ? 152 : 31;
    float s1 = kind == 1 || kind == 3 ? 1.2f : 2.2f;
    float s2 = kind == 1 || kind == 3 ? 0.3f : 1.3f;
    int32_t n, k, gt;
    int rc;

    tr_projectile_resize(proj, 22, 22);
    for (n = 0; n < 30; n++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 80; n++) {
        int32_t ds = 6000;
        float vx = 0.0f, vy = 0.0f;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             dt, 0.0f, 0.0f, 100, 0, 0, 0, 0, s1, &ds);
        if (rc == TR_TICK_OK && kind == 0)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (kind == 0)
            vy -= 1.2f;
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 7.0f, vy * 7.0f);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             dt, 0.0f, 0.0f, 100, 0, 0, 0, 0, s2, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (kind == 0)
            vy -= 1.2f;
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 4.0f, vy * 4.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 1; n <= 2; n++) {
        for (k = 0; k < 4; k++) {
            int32_t gs = 600;
            tr_tick_gore_t *g;

            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56035u);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            g = gore_slot_obj(sim, gs);
            gore_mul_vel(g, n == 1 ? 0.4f : 0.8f);
            gore_add_vel(g, k_s[k][0], k_s[k][1]);
        }
    }
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    return kill_fluid_spread(sim, proj, kind == 3 ? 3.5f : 3.0f, kind);
}

static int kill_dirt_bomb(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Dirt Bomb 910 / Sticky Dirt Bomb 911. Projectile.cs 55963-56003.
     * Sound skipped. */
    static const float k_s[4][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } };
    int32_t n, k, gt;
    int rc;

    tr_projectile_resize(proj, 22, 22);
    for (n = 0; n < 30; n++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 80; n++) {
        int32_t ds = 6000;
        float vx = 0.0f, vy = 0.0f;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             0, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.2f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 4.0f, (vy - 1.2f) * 4.0f);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             0, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.3f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 2.0f, (vy - 1.2f) * 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 1; n <= 2; n++) {
        for (k = 0; k < 4; k++) {
            int32_t gs = 600;
            tr_tick_gore_t *g;

            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 55990u);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            g = gore_slot_obj(sim, gs);
            gore_mul_vel(g, n == 1 ? 0.4f : 0.8f);
            gore_add_vel(g, k_s[k][0], k_s[k][1]);
        }
    }
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    return kill_fluid_spread(sim, proj, 4.2f, 4);
}

static int kill_style16_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int32_t gt;

    /* Projectile.cs 56744-56791 and 56815-56867. Sound skipped. NewDust
     * culled. Gore.NewGore runs at netMode 0. */
    if (proj->type == 773) {
        /* Scarab Bomb. Projectile.cs 56631-56742. Sound skipped. The first
         * DirectionTo / rotation is overwritten by the snap rotation. */
        int32_t sx, sy, k;
        float num938, f1, num941f;
        double rad;
        tr_tick_vec2_t c, v74;
        int flag4;

        tr_projectile_scarab_dig_snap8(sim, proj, &sx, &sy);
        num938 = (float)atan2((double)sy, (double)sx) + 3.14159274f / 2.0f;
        rad = (double)num938;
        tr_projectile_resize(proj, 80, 80);
        for (n = 0; n < 60; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, ds, "color", 0, 0, 0, 229);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 56650u) == 0) {
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                             1.0f + (float)tr_rng_next_max(&sim->main_rand, 10,
                                                                           56652u) * 0.1f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_color(sim, ds, "color", 0, 0, 0, 204);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (n = 0; n < 30; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 59, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
            if (fabsf(proj->velocity.x) > 0.25f)
                proj->velocity.x *= 0.25f / fabsf(proj->velocity.x);
            rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 8.0f, 8.0f);
            if (rc == TR_TICK_OK)
                rc = scarab_rotate_dust_vel(sim, ds, rad);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 59, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = scarab_rotate_dust_vel(sim, ds, rad);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.5f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 59, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 4.0f, 4.0f);
            if (rc == TR_TICK_OK)
                rc = scarab_rotate_dust_vel(sim, ds, rad);
            if (rc != TR_TICK_OK)
                return rc;
        }
        flag4 = (sx < 0 ? -sx : sx) + (sy < 0 ? -sy : sy) == 1;
        c.x = proj->position.x + (float)(proj->width / 2);
        c.y = proj->position.y + (float)(proj->height / 2);
        for (k = 1; k <= 3; k++) {
            float num942 = 3.14159274f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 56684u);
            float num943;

            num941f = (float)k;
            for (num943 = 0.0f; num943 < 1.0f; num943 += 1.0f / 12.0f) {
                int32_t ds = 6000;
                float f6 = 3.14159274f * 2.0f * num943 + num942;
                tr_tick_vec2_t v13;

                v13.x = (float)cos((double)f6) * 0.7f;
                v13.y = (float)sin((double)f6) * 0.3f;
                rc = tr_npc_dust_new(sim, c.x, c.y, 0, 0, 59, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", c.x, c.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", v13.x, v13.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
                f1 = num941f + (float)tr_rng_next_double(&sim->main_rand, 56693u) * 0.6f;
                rc = tr_npc_dust_scale_velocity(sim, ds, f1, f1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, 0.0f - num941f * 0.8f);
                if (rc == TR_TICK_OK)
                    rc = scarab_rotate_dust_vel(sim, ds, rad);
                if (rc != TR_TICK_OK)
                    return rc;
                if (flag4)
                    f1 = (float)tr_rng_next_double(&sim->main_rand, 56698u) * 11.0f + 6.0f;
                else
                    f1 = (float)tr_rng_next_double(&sim->main_rand, 56702u) * 7.0f + 5.0f;
                rc = tr_npc_dust_add_velocity(sim, ds, (float)sx * f1, (float)sy * f1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        v74.x = (float)cos((double)(num938 - 3.14159274f / 2.0f));
        v74.y = (float)sin((double)(num938 - 3.14159274f / 2.0f));
        {
            int32_t gx, gy;

            for (gx = -1; gx <= 1; gx += 2) {
                for (gy = -1; gy <= 1; gy += 2) {
                    int32_t gs = 600;
                    tr_tick_gore_t *g;

                    gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56711u);
                    rc = gore_new(sim, c.x - 20.0f, c.y - 20.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
                    if (rc != TR_TICK_OK)
                        return rc;
                    g = gore_slot_obj(sim, gs);
                    gore_mul_vel(g, 0.5f);
                    gore_add_vel(g, v74.x * 3.0f, v74.y * 3.0f);
                    gore_add_vel(g, (float)gx * 0.2f, (float)gy * 0.2f);
                }
            }
        }
        tr_projectile_resize(proj, 10, 10);
        if (proj->owner == sim->world.my_player)
            return tr_projectile_scarab_explode(sim, proj, sx, sy);
        return TR_TICK_OK;
    }
    if (proj->type == 588) {
        /* Happy Grenade. Projectile.cs 56576-56630. Sound skipped. position =
         * Center, 22x22, Center = position is Resize(22, 22). */
        static const float k_hg[4][2] = { {1.0f, 1.0f}, {-1.0f, 1.0f}, {1.0f, -1.0f},
                                          {-1.0f, -1.0f} };
        tr_projectile_resize(proj, 22, 22);
        for (n = 0; n < 8; n++) {
            int32_t ds = 6000;
            int32_t dt = 219 + tr_rng_next_max(&sim->main_rand, 5, 56583u);

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 15; n++) {
            int32_t ds = 6000;
            int32_t dt = 139 + tr_rng_next_max(&sim->main_rand, 4, 56591u);

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.6f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            dt = 139 + tr_rng_next_max(&sim->main_rand, 4, 56595u);
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.9f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 4; n++) {
            int32_t slot = 600;
            tr_tick_gore_t *g;

            if (tr_rng_next_max(&sim->main_rand, 2, 56600u + 8u * (uint32_t)n) != 0)
                continue;
            gt = tr_rng_next_range(&sim->main_rand, 276, 283, 56601u + 8u * (uint32_t)n);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            g = gore_slot_obj(sim, slot);
            gore_mul_vel(g, 0.4f);
            gore_add_vel(g, k_hg[n][0], k_hg[n][1]);
        }
        return TR_TICK_OK;
    }
    if (proj->type == 28 || proj->type == 30 || proj->type == 37 || proj->type == 75
        || proj->type == 102
        || proj->type == 164 || proj->type == 397 || proj->type == 517
        || proj->type == 516 || proj->type == 519) {
        /* Projectile.cs 56744-56791 (critters lane: real Dust.NewDust; the
         * dummy 6000 takes the writes off-screen). */
        static const float k_gd[4][2] = { {1.0f, 1.0f}, {-1.0f, 1.0f}, {1.0f, -1.0f},
                                          {-1.0f, -1.0f} };
        tr_projectile_resize(proj, 22, 22);
        for (n = 0; n < 20; n++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 10; n++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 4; n++) {
            int32_t slot = 600;
            tr_tick_gore_t *g;
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56772u + 5u * (uint32_t)n);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            g = tr_tick_gore_slot(sim, slot);
            if (g) {
                g->velocity[0] *= 0.4f;
                g->velocity[1] *= 0.4f;
                g->velocity[0] += k_gd[n][0];
                g->velocity[1] += k_gd[n][1];
            }
        }
        if (proj->type == 102) {
            /* Prime's bomb blast. Projectile.cs 56792-56806 (critters lane):
             * 128x128 around the centre, damage 40, Damage(), then back to
             * the saved position at 22x22. */
            tr_tick_vec2_t saved = proj->position;
            proj->position.x += (float)(proj->width / 2);
            proj->position.y += (float)(proj->height / 2);
            proj->width = 128;
            proj->height = 128;
            proj->position.x -= (float)(proj->width / 2);
            proj->position.y -= (float)(proj->height / 2);
            proj->damage = 40;
            rc = tr_projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            proj->position = saved;
            proj->width = 22;
            proj->height = 22;
        }
        if (proj->type == 75) {
            /* Happy Grenade. Projectile.cs 56807-56813: Resize(128, 128),
             * damage 60, knockBack 8, Damage(), Resize(22, 22). */
            tr_projectile_resize(proj, 128, 128);
            proj->damage = 60;
            proj->knock_back = 8.0f;
            rc = tr_projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            tr_projectile_resize(proj, 22, 22);
        }
        return TR_TICK_OK;
    }
    if (proj->type == 29 || proj->type == 108 || proj->type == 470 || proj->type == 637
        || proj->type == 1002) {
        int32_t slots[8];
        int32_t gi;
        float gx;
        float gy;
        const float dv[8][2] = {
            { 1.5f, 1.5f }, { -1.5f, 1.5f }, { 1.5f, -1.5f }, { -1.5f, -1.5f },
            { 1.5f, 1.5f }, { -1.5f, 1.5f }, { 1.5f, -1.5f }, { -1.5f, -1.5f }
        };

        /* Projectile.cs 56815-56867. Type 29 resizes to 200 for dust/gore.
         * Type 108 keeps its current size until the trailing 10x10 resize. */
        if (proj->type == 29)
            tr_projectile_resize(proj, 200, 200);
        for (n = 0; n < 50; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 80; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 3.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        gx = proj->position.x + (float)(proj->width / 2) - 24.0f;
        gy = proj->position.y + (float)(proj->height / 2) - 24.0f;
        for (n = 0; n < 8; n++) {
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56843u);
            rc = gore_new(sim, gx, gy, 0.0f, 0.0f, gt, 1.5f, &slots[n]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (gi = 0; gi < 8; gi++) {
            gore_add_vel(gore_slot_obj(sim, slots[gi]), dv[gi][0], dv[gi][1]);
        }
        tr_projectile_resize(proj, 10, 10);
        return TR_TICK_OK;
    }
    if ((proj->type >= 139 && proj->type <= 144) || proj->type == 340 || proj->type == 341) {
        /* Rockets III-IV blast. Projectile.cs 56427-56496. Sound skipped. */
        static const float k_bs[3] = { 0.33f, 0.66f, 1.0f };
        static const float k_bx[4] = { 1.0f, -1.0f, 1.0f, -1.0f };
        static const float k_by[4] = { 1.0f, 1.0f, -1.0f, -1.0f };
        int32_t k;

        tr_projectile_resize(proj, 80, 80);
        for (n = 0; n < 40; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 56440u) == 0) {
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                             1.0f + (float)tr_rng_next_max(&sim->main_rand, 10,
                                                                           56442u) * 0.1f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (n = 0; n < 70; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 3.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 3; n++) {
            for (k = 0; k < 4; k++) {
                int32_t gs = 600;
                tr_tick_gore_t *g;

                gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56466u);
                rc = gore_new(sim, proj->position.x + (float)(proj->width / 2) - 24.0f,
                              proj->position.y + (float)(proj->height / 2) - 24.0f, 0.0f, 0.0f,
                              gt, 1.0f, &gs);
                if (rc != TR_TICK_OK)
                    return rc;
                g = gore_slot_obj(sim, gs);
                gore_mul_vel(g, k_bs[n]);
                gore_add_vel(g, k_bx[k], k_by[k]);
            }
        }
        tr_projectile_resize(proj, 10, 10);
        return TR_TICK_OK;
    }
    if ((proj->type >= 133 && proj->type <= 138) || proj->type == 338 || proj->type == 339
        || proj->type == 930 || proj->type == 303) {
        /* Rocket blast (133 group). Projectile.cs 56372-56425. Sound skipped. */
        const float sx[4] = { 1.0f, -1.0f, 1.0f, -1.0f };
        const float sy[4] = { 1.0f, 1.0f, -1.0f, -1.0f };
        int32_t k;

        tr_projectile_resize(proj, 22, 22);
        for (n = 0; n < 30; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 20; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 3.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 7.0f, 7.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 2; n++) {
            float num908 = n == 1 ? 0.8f : 0.4f;

            for (k = 0; k < 4; k++) {
                int32_t gs = 600;
                tr_tick_gore_t *g;

                gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56386u);
                rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &gs);
                if (rc != TR_TICK_OK)
                    return rc;
                g = gore_slot_obj(sim, gs);
                gore_mul_vel(g, num908);
                gore_add_vel(g, sx[k], sy[k]);
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 776 || proj->type == 780 || proj->type == 777 || proj->type == 781
        || proj->type == 778 || proj->type == 782 || proj->type == 803 || proj->type == 804) {
        /* Cluster rockets. Projectile.cs 56305-56370. Sound skipped. */
        static const float k_s[4][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } };
        int32_t k;

        tr_projectile_resize(proj, 22, 22);
        for (n = 0; n < 30; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 40; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 3.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 7.0f, 7.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.3f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 4.0f, 4.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 8; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 226, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.3f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 4.0f, 4.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 4; k++) {
            int32_t gs = 600;
            tr_tick_gore_t *g;

            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56340u);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            g = gore_slot_obj(sim, gs);
            gore_mul_vel(g, 0.8f);
            gore_add_vel(g, k_s[k][0], k_s[k][1]);
        }
        if (proj->owner == sim->world.my_player) {
            /* Projectile.cs 56352-56369: six fragments, damage / 2, from this. */
            int32_t frag = 779, pk = (int32_t)(proj - sim->projectiles);
            float num900, num901;

            if (proj->type == 780 || proj->type == 781 || proj->type == 782)
                frag = 783;
            if (proj->type == 803)
                frag = 862;
            if (proj->type == 804)
                frag = 863;
            num900 = (float)tr_rng_next_double(&sim->main_rand, 56359u)
                * ((float)3.14159265358979323846 * 2.0f);
            for (num901 = 0.0f; num901 < 1.0f; num901 += 1.0f / 6.0f) {
                float f5 = num900 + num901 * ((float)3.14159265358979323846 * 2.0f);
                float m = 4.0f + (float)tr_rng_next_double(&sim->main_rand, 56362u) * 2.0f;
                float vx = (float)cos((double)f5) * m;
                float vy = (float)sin((double)f5) * m + 1.0f * -1.0f;
                int32_t ps = -1;

                rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2),
                                       proj->position.y + (float)(proj->height / 2), vx, vy,
                                       frag, proj->damage / 2, 0.0f, proj->owner, 0.0f, 0.0f,
                                       0.0f, &ps);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                    sim->projectiles[ps].crit += proj->crit;
                    sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                    sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                    sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                    sim->projectiles[ps].time_left
                        -= tr_rng_next_max(&sim->main_rand, 30, 56367u);
                }
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 910 || proj->type == 911)
        return kill_dirt_bomb(sim, proj);
    if (proj->type == 784 || proj->type == 785 || proj->type == 786 || proj->type == 805
        || proj->type == 903)
        return kill_fluid_rocket(sim, proj, 0);
    if (proj->type == 787 || proj->type == 788 || proj->type == 789 || proj->type == 806
        || proj->type == 904)
        return kill_fluid_rocket(sim, proj, 1);
    if (proj->type == 790 || proj->type == 791 || proj->type == 792 || proj->type == 807
        || proj->type == 905)
        return kill_fluid_rocket(sim, proj, 2);
    if (proj->type == 799 || proj->type == 800 || proj->type == 801 || proj->type == 810
        || proj->type == 906)
        return kill_fluid_rocket(sim, proj, 3);
    if (proj->type == 793 || proj->type == 796 || proj->type == 794 || proj->type == 797
        || proj->type == 795 || proj->type == 798 || proj->type == 808 || proj->type == 809) {
        /* Mini nukes. Projectile.cs 56171-56260. Sound skipped. */
        static const float k_s[4][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } };
        const float num878 = 3.0f;
        int32_t k, num882;
        float cx, cy;

        tr_projectile_resize(proj, 50, 50);
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
#define NUKE_DIR(ds, nx, ny)                                                          \
    do {                                                                              \
        float _px = 0.0f, _py = 0.0f, _dx, _dy, _inv;                                 \
        rc = tr_npc_dust_get_vec2(sim, (ds), "position", &_px, &_py);                 \
        _dx = _px - cx;                                                               \
        _dy = _py - cy;                                                               \
        (nx) = 0.0f;                                                                  \
        (ny) = 0.0f;                                                                  \
        if (!(_dx == 0.0f && _dy == 0.0f) && !isnan(_dx) && !isnan(_dy)) {           \
            _inv = 1.0f / (float)sqrt((double)(_dx * _dx + _dy * _dy));               \
            (nx) = _dx * _inv;                                                        \
            (ny) = _dy * _inv;                                                        \
        }                                                                             \
    } while (0)
        for (n = 0; n < 50; n++) {
            int32_t ds = 6000;
            float nx, ny, m;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            NUKE_DIR(ds, nx, ny);
            if (rc != TR_TICK_OK)
                return rc;
            m = 2.0f + (float)tr_rng_next_max(&sim->main_rand, 5, 56182u) * 0.1f;
            nx *= m;
            ny *= m;
            ny -= num878 * 0.5f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx, ny);
            /* Color.Black * 0.9f = (0, 0, 0, 229); * 0.8f = (0, 0, 0, 204). */
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, ds, "color", 0, 0, 0, 229);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 56185u) == 0) {
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(
                        sim, ds, "fadeIn",
                        1.0f + (float)tr_rng_next_max(&sim->main_rand, 10, 56187u) * 0.1f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_color(sim, ds, "color", 0, 0, 0, 204);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (n = 0; n < 30; n++) {
            int32_t ds = 6000;
            float nx, ny, m;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
            NUKE_DIR(ds, nx, ny);
            if (rc != TR_TICK_OK)
                return rc;
            m = 5.5f + (float)tr_rng_next_max(&sim->main_rand, 61, 56200u) * 0.1f;
            nx *= m;
            ny *= m;
            ny -= num878 * 0.5f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx, ny);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            NUKE_DIR(ds, nx, ny);
            if (rc != TR_TICK_OK)
                return rc;
            ny -= num878 * 0.25f;
            m = 1.5f + (float)tr_rng_next_max(&sim->main_rand, 5, 56206u) * 0.1f;
            nx *= m;
            ny *= m;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx, ny);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", n % 2 == 0);
            if (rc != TR_TICK_OK)
                return rc;
            NUKE_DIR(ds, nx, ny);
            if (rc != TR_TICK_OK)
                return rc;
            m = 3.0f + (float)tr_rng_next_max(&sim->main_rand, 21, 56213u) * 0.2f;
            nx *= m;
            ny *= m;
            ny -= num878 * 0.5f;
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.2f);
            if (rc != TR_TICK_OK)
                return rc;
            if (n % 2 != 0) {
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.4f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f);
            } else {
                m = 2.0f + (float)tr_rng_next_max(&sim->main_rand, 5, 56221u) * 0.2f;
                nx *= m;
                ny *= m;
                ny -= num878 * 0.5f;
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx, ny);
            if (rc != TR_TICK_OK)
                return rc;
        }
#undef NUKE_DIR
        for (num882 = 1; num882 <= 3; num882++) {
            const int32_t num881 = 0;
            float num883 = (float)3.14159265358979323846 * 2.0f
                * (float)tr_rng_next_double(&sim->main_rand, 56228u);
            float num884;

            for (num884 = 0.0f; num884 < 1.0f; num884 += 1.0f / 11.0f) {
                float f4 = (float)3.14159265358979323846 * 2.0f * num884 + num883;
                float sx = (float)cos((double)f4), sy = (float)sin((double)f4);
                tr_tick_vec2_t sp;
                float v71x, v71y, r;
                int32_t ds = 6000;
                float vx, vy;

                sy *= 0.4f;
                sp = tr_rotated_by(sx, sy, (double)((float)num881 - (float)3.14159265358979323846));
                r = (float)num881 - (float)3.14159265358979323846 / 2.0f;
                v71x = (float)cos((double)r);
                v71y = (float)sin((double)r);
                rc = tr_npc_dust_new(sim, cx + v71x * 16.0f * 0.0f, cy + v71y * 16.0f * 0.0f, 0,
                                     0, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + v71x * 16.0f * 0.0f,
                                              cy + v71y * 16.0f * 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.8f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
                {
                    float m = (float)num882
                        * ((float)tr_rng_next_double(&sim->main_rand, 56240u) * 2.0f + 0.2f);

                    vx = sp.x * m;
                    vy = sp.y * m;
                }
                vx += v71x * 0.8f * (float)num882;
                vy += v71y * 0.8f * (float)num882;
                vx *= 2.0f;
                vy *= 2.0f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (n = 1; n <= 3; n++) {
            for (k = 0; k < 4; k++) {
                int32_t gs = 600;
                tr_tick_gore_t *g;

                gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56250u);
                rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f,
                              &gs);
                if (rc != TR_TICK_OK)
                    return rc;
                g = gore_slot_obj(sim, gs);
                gore_mul_vel(g, (float)n / 3.0f);
                gore_add_vel(g, k_s[k][0], k_s[k][1]);
            }
        }
        tr_projectile_resize(proj, 10, 10);
        return TR_TICK_OK;
    }
    if (proj->type == 779 || proj->type == 783 || proj->type == 862 || proj->type == 863) {
        /* Cluster fragments. Projectile.cs 56262-56303. */
        static const float k_s[4][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } };
        int32_t k;

        tr_projectile_resize(proj, 22, 22);
        for (n = 0; n < 15; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.8f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 5; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.5f, 2.5f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 3; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 226, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 4; k++) {
            int32_t gs = 600;
            tr_tick_gore_t *g;
            if (tr_rng_next_max(&sim->main_rand, 5, 56292u) != 0)
                continue;
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56293u);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            g = gore_slot_obj(sim, gs);
            gore_mul_vel(g, 0.2f);
            if (g)
                g->scale *= 0.65f;
            gore_add_vel(g, k_s[k][0] * 0.5f, k_s[k][1] * 0.5f);
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill visual type=%d Projectile.cs 56744",
                            (int)proj->type);
}

static int kill_style49_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int32_t gt;
    int32_t slot;
    int32_t slots[4];
    float ivx;
    float ivy;
    tr_tick_gore_t *obj;

    /* Projectile.cs 54886-54943. Sound skipped under dedServ. Dust.NewDust
     * screen-culls before RNG. Gore.NewGore runs at netMode 0. */
    if (proj->ai[0] == -3.0f)
        return TR_TICK_OK;
    /* SoundEngine.PlaySound(4, ...) then Item14. SoundEngine.cs 87. */
    ivx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 54889u) * 0.2f;
    ivy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 54889u) * 0.2f;
    rc = gore_new(sim, proj->position.x, proj->position.y, ivx, ivy, 76, 1.0f,
                  &slot);
    if (rc != TR_TICK_OK)
        return rc;
    gore_add_vel(gore_slot_obj(sim, slot),
                 -(proj->velocity.x * 0.5f), -(proj->velocity.y * 0.5f));
    ivx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 54892u) * 0.2f;
    ivy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 54892u) * 0.2f;
    rc = gore_new(sim, proj->position.x, proj->position.y, ivx, ivy, 77, 1.0f,
                  &slot);
    if (rc != TR_TICK_OK)
        return rc;
    gore_add_vel(gore_slot_obj(sim, slot),
                 -(proj->velocity.x * 0.5f), -(proj->velocity.y * 0.5f));
    for (n = 0; n < 20; n++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 10; n++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 4; n++) {
        gt = tr_rng_next_range(&sim->main_rand, 61, 64, 54912u);
        rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt,
                      1.0f, &slots[n]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 4; n++) {
        obj = gore_slot_obj(sim, slots[n]);
        gore_mul_vel(obj, 0.4f);
        if (n == 0)
            gore_add_vel(obj, 1.0f, 1.0f);
        else if (n == 1)
            gore_add_vel(obj, -1.0f, 1.0f);
        else if (n == 2)
            gore_add_vel(obj, 1.0f, -1.0f);
        else
            gore_add_vel(obj, -1.0f, -1.0f);
    }
    if (proj->damage > 0) {
        /* Projectile.cs 54932-54942. */
        tr_projectile_resize(proj, 128, 128);
        if (proj->ai[0] == -2.0f)
            proj->hostile = 1;
        return projectile_damage(sim, proj);
    }
    return TR_TICK_OK;
}

static int kill_explode_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return tr_projectile_kill_explode_tiles(sim, proj);
}

static int kill_style18_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int i;
    int rc;

    /* Projectile.cs 53973-53980 (263) and 55351-55357 (44/45).
     * PlaySound skipped under dedServ. Dust.NewDust screen-culls. */
    if (proj->type == 274)
        return TR_TICK_OK;
    if (proj->type == 263) {
        for (i = 0; i < 15; i++) {
            /* NewDust Alpha and Scale arguments draw left to right first. */
            int32_t al = tr_rng_next_range(&sim->main_rand, 0, 101, 53976u);
            float sc = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 40, 53976u) * 0.01f;
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 92, proj->velocity.x, proj->velocity.y, al, 0, 0,
                                 0, 0, sc, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 30; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 27, proj->velocity.x, proj->velocity.y, 100, 0, 0, 0,
                             0, 1.7f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 27, proj->velocity.x, proj->velocity.y, 100, 0, 0, 0,
                             0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_style25_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int count;
    float scale_mul;
    float vel_mul;
    int rc;

    /* Projectile.cs 54319-54440. Sound skipped under dedServ. NewDust is
     * culled off-screen before RNG; Next(2) and dummy-slot scale writes
     * still run. velocity *= factor is the projectile field. */
    if (proj->type == 1005) {
        count = 10;
        scale_mul = 1.1f;
        vel_mul = 1.6f;
    } else if (proj->type == 99 || proj->type == 1013 || proj->type == 727
               || proj->type == 1014 || proj->type == 1021) {
        count = 30;
        scale_mul = 1.4f;
        vel_mul = 1.9f;
    } else if (proj->type == 655) {
        int32_t want;
        int32_t avail;
        int32_t i;
        int32_t slot;
        tr_tick_vec2_t center;
        /* Projectile.cs 54409-54440. Sound skipped. Dust culled. NPC.NewNPC
         * from the projectile source. */
        for (n = 0; n < 30; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 147, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 54342u) == 0) {
                rc = tr_npc_dust_scale_mul(sim, ds, 1.4f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            proj->velocity.x *= 1.9f;
            proj->velocity.y *= 1.9f;
        }
        if (sim->world.net_mode != 1 && !proj->wet) {
            want = 2;
            if (tr_rng_next_max(&sim->main_rand, 3, 54423u) == 0)
                want++;
            if (tr_rng_next_max(&sim->main_rand, 3, 54426u) == 0)
                want++;
            if (tr_rng_next_max(&sim->main_rand, 3, 54429u) == 0)
                want++;
            avail = 0;
            for (i = 0; i < 100 && i < sim->npc_count; i++) {
                if (!sim->npcs[i].active) {
                    avail++;
                    if (avail >= want)
                        break;
                }
            }
            if (i >= sim->npc_count) {
                for (; i < 100 && i < TR_TICK_SIM_NPC_CAP; i++) {
                    avail++;
                    if (avail >= want)
                        break;
                }
            }
            if (avail > want)
                avail = want;
            center = entity_center(proj->position, proj->width, proj->height);
            for (n = 0; n < avail; n++) {
                int32_t ntype = tr_rng_next_range(&sim->main_rand, 210, 212,
                                                  54433u);
                rc = tr_npc_new(sim, tr_f32_to_i32(center.x),
                                tr_f32_to_i32(center.y), ntype, 1,
                                0.0f, 0.0f, 0.0f, 0.0f, 0, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                {
                    /* The two draws run even when NewNPC returned slot 200. */
                    float nvx = (float)tr_rng_next_range(&sim->main_rand, -200, 201, 54436u)
                        * 0.002f;
                    float nvy = (float)tr_rng_next_range(&sim->main_rand, -200, 201, 54437u)
                        * 0.002f;

                    if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP && slot < sim->npc_count) {
                        sim->npcs[slot].velocity.x = nvx;
                        sim->npcs[slot].velocity.y = nvy;
                        sim->npcs[slot].net_update = 1;
                    }
                }
            }
        }
        return TR_TICK_OK;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 54319",
                                (int)proj->type);
    }
    for (n = 0; n < count; n++) {
        /* Dust.NewDust(position, w, h, num563). Projectile.cs 54320-54346, 54356-54365. */
        int32_t dt = proj->type == 1013 ? 243 : proj->type == 727 ? 40
            : proj->type == 1014 ? 12 : proj->type == 1021 ? 323 : 1;
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 2, 54342u) == 0) {
            rc = tr_npc_dust_scale_mul(sim, ds, scale_mul);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->velocity.x *= vel_mul;
        proj->velocity.y *= vel_mul;
    }
    if (proj->type == 1014 && proj->owner == sim->world.my_player) {
        /* Projectile.cs 54350-54353. Life Crystal item 29. Leave NewItem
         * newAndShiny. */
        return item_new_item(sim, tr_f32_to_i32(proj->position.x),
                             tr_f32_to_i32(proj->position.y),
                             proj->width, proj->height, 29, 1, 2);
    }
    return TR_TICK_OK;
}

static int kill_style28_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int rc = TR_TICK_OK;
    int n_dust;
    int32_t ds;
    float px = proj->position.x, py = proj->position.y;
    int32_t w = proj->width, h = proj->height;

    /* Projectile.cs 54570-54635. Sound skipped under dedServ. Each
     * Dust.NewDust may cull to Main.dust[6000]; writes still land there. */
    if (proj->type == 129)
        return TR_TICK_OK;
    if (proj->type == 967) {
        for (n = 0; n < 20 && rc == TR_TICK_OK; n++) {
            float sc = 0.5f + (float)tr_rng_next_range(&sim->main_rand, -20, 40, 54573u) * 0.01f;
            tr_tick_vec2_t circ;

            ds = 6000;
            rc = tr_npc_dust_new(sim, px, py, w, h, 219, proj->velocity.x, proj->velocity.y, 0,
                                 0, 0, 0, 0, sc, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK) {
                circ = next_vector2_circular(sim, 6.0f, 6.0f, 54575u);
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", circ.x, circ.y);
            }
        }
        return rc;
    }
    if (proj->type == 177) {
        for (n = 0; n < 20 && rc == TR_TICK_OK; n++) {
            int32_t al = tr_rng_next_range(&sim->main_rand, 0, 101, 54587u);
            float sc = 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 40, 54587u) * 0.01f;

            ds = 6000;
            rc = tr_npc_dust_new(sim, px, py, w, h, 137, 0.0f, 0.0f, al, 0, 0, 0, 0, sc, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.2f),
                                              -(proj->old_velocity.y * 0.2f));
            if (rc != TR_TICK_OK)
                break;
            if (tr_rng_next_max(&sim->main_rand, 3, 54590u) == 0) {
                rc = tr_npc_dust_scale_mul(sim, ds, 0.8f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            } else {
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            }
        }
        return rc;
    }
    if (proj->type == 119 || proj->type == 118 || proj->type == 128
        || proj->type == 359) {
        n_dust = 10;
        if (proj->type == 119 || proj->type == 359)
            n_dust = 20;
        for (n = 0; n < n_dust && rc == TR_TICK_OK; n++) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, px, py, w, h, 92, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                break;
            if (tr_rng_next_max(&sim->main_rand, 3, 54609u) != 0) {
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(sim, ds, 1.75f);
            } else {
                rc = tr_npc_dust_scale_mul(sim, ds, 0.5f);
            }
        }
        return rc;
    }
    if (proj->type == 309) {
        for (n = 0; n < 10 && rc == TR_TICK_OK; n++) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, px, py, w, h, 185, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 54627u) == 0) {
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(sim, ds, 1.75f);
            }
        }
        return rc;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill visual type=%d Projectile.cs 54570",
                            (int)proj->type);
}

static int projectile_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

static int block_below_makes_sand_fall(const tr_tick_sim_t *sim, int32_t i,
                                       int32_t j)
{
    const tr_world_t *w;
    uint16_t t;
    int nactive2;
    int solid;

    /* WorldGen.BlockBelowMakesSandFall. WorldGen.cs 64893-64911. */
    if (j >= sim->world.max_tiles_y - 1)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, i, j + 1))
        return 0;
    if (!tile_nactive_at(w, i, j + 1))
        return 1;
    if (tile_in_world(w, i, j + 2))
        nactive2 = tile_nactive_at(w, i, j + 2);
    else
        nactive2 = 0;
    t = tile_type_at(w, i, j + 1);
    solid = 0;
    if (t < 699)
        solid = sim->world.tile_solid[t] ? 1 : 0;
    if (!nactive2 && (!tile_active_at(w, i, j + 1) || !solid))
        return 1;
    if (tile_active_at(w, i, j + 1) && t == 165)
        return 1;
    return 0;
}

static int kill_style10_place(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w;
    int32_t num1022;
    int32_t num1023;
    int32_t num1024;
    int32_t num1025;
    int flag5;
    int flag6;
    int placed;
    int rc;

    /* Projectile.Kill aiStyle 10. Projectile.cs 57160-57312. */
    if (proj->type >= 736 && proj->type <= 738) {
        int n;
        int32_t tx;
        int32_t ty;
        /* Projectile.cs 57146-57158. Sound skipped. */
        for (n = 0; n < 3; n++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, 16, 16,
                                 proj->type - 736 + 275, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        tx = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2)) / 16.0f);
        ty = tr_f32_to_i32((proj->position.y + (float)(proj->height / 2)) / 16.0f)
            + 1;
        if (proj->owner == sim->world.my_player
            && tile_in_world(&sim->ck->world, tx, ty)
            && tile_active_at(&sim->ck->world, tx, ty)
            && tr_tile_sets_cracked_bricks((int32_t)tile_type_at(&sim->ck->world,
                                                                 tx, ty))
            && tr_rng_next_max(&sim->main_rand, 2, 57154u) == 0) {
            rc = tr_tick_kill_tile(sim, tx, ty);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    w = &sim->ck->world;
    num1022 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
    num1023 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16;
    num1024 = 0;
    num1025 = 2;
    if (proj_type_ok(proj->type)
        && !tr_proj_sets_falling_block_tile_item_is_null(proj->type)) {
        num1024 = tr_proj_sets_falling_block_tile_item_tile_type(proj->type);
        num1025 = tr_proj_sets_falling_block_tile_item_item_type(proj->type);
    }
    if (proj->type == 31 && proj->ai[0] == 2.0f)
        num1025 = 0;
    if (proj->type == 109) {
        int32_t closest;
        float dx;
        float dy;
        float dist;
        const tr_tick_player_t *pl;
        closest = find_closest_player(sim, proj->position, proj->width,
                                      proj->height);
        if (closest < 0 || closest >= TR_TICK_SIM_PLAYER_CAP)
            closest = 0;
        pl = &sim->players[closest];
        dx = (proj->position.x + (float)(proj->width / 2))
            - (pl->position.x + (float)(pl->width / 2));
        dy = (proj->position.y + (float)(proj->height / 2))
            - (pl->position.y + (float)(pl->height / 2));
        dist = (float)sqrt((double)(dx * dx + dy * dy));
        if ((double)dist > (double)sim->world.logic_check_screen_width * 0.75) {
            num1024 = -1;
            num1025 = 593;
        }
    }
    /* Projectile.cs 57273-57276: Main.tile[x, y] out of world yields a null
     * tile, so nactive()/active() are false and the half-brick shift is
     * skipped; WorldGen.PlaceTile then no-ops on the bounds check
     * (WorldGen.cs 42879) and the num1025 drop still runs. The tile_*
     * helpers return 0 out of world, matching the null-tile reads. */
    if (tile_nactive_at(w, num1022, num1023) && tile_half_at(w, num1022, num1023)
        && proj->velocity.y > 0.0f
        && fabsf(proj->velocity.y) > fabsf(proj->velocity.x))
        num1023--;
    if (!tile_active_at(w, num1022, num1023) && num1024 >= 0) {
        flag5 = 0;
        flag6 = 0;
        if (num1023 < sim->world.max_tiles_y - 2) {
            if (tile_in_world(w, num1022, num1023 + 1)
                && tile_active_at(w, num1022, num1023 + 1)) {
                if (tile_type_at(w, num1022, num1023 + 1) == 314)
                    flag6 = 1;
                if (block_below_makes_sand_fall(sim, num1022, num1023))
                    flag6 = 1;
            }
        }
        /* WorldGen.cs 43614-43616 tenthAnniversaryWorld color(7) for
         * 53/396/397 is painted inside tr_worldgen_place_tile. */
        if (!flag6) {
            tr_tick_dirty_bind(sim);
            rc = tr_tick_place_tile_result(sim, num1022, num1023, num1024, 0, 1,
                                           -1, 0, &placed);
            tr_tick_dirty_unbind();
            if (rc != TR_TICK_OK)
                return rc;
            flag5 = placed;
        }
        if (!flag6 && tile_active_at(w, num1022, num1023)
            && (int32_t)tile_type_at(w, num1022, num1023) == num1024) {
            if (tile_in_world(w, num1022, num1023 + 1)
                && (tile_half_at(w, num1022, num1023 + 1)
                    || tile_slope_at(w, num1022, num1023 + 1) != 0)) {
                rc = tr_projectile_tiles_slope(sim, num1022, num1023 + 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (!flag5 && num1025 > 0) {
            /* Item.NewItem keeps newAndShiny (Item.cs 50562); the aiStyle
             * 10 drop does not clear it. Projectile.cs 57304-57305 (dr-114). */
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, num1025, 1, 2);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (num1025 > 0) {
        rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                           tr_f32_to_i32(proj->position.y),
                           proj->width, proj->height, num1025, 1, 2);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_style195_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int l;
    int m;
    int32_t gt;
    int32_t slot;
    tr_tick_gore_t *obj;

    /* Projectile.cs 50739-50783. Sound skipped under dedServ. Achievements
     * only when Y is at or above 16*offScreenRange; that branch stays
     * fail-closed. NewDust is culled off-screen before RNG. Gore.NewGore
     * runs at netMode 0. */
    if (proj->position.y - (float)proj->height
        <= (float)(16 * sim->world.off_screen_range)
        && proj->owner == sim->world.my_player) {
        /* Achievement condition TO_INFINITY_AND_BEYOND "Do" completes here
         * (Projectile.cs 50740-50741); achievement state is presentation, no
         * sim-visible effect. Sound stop/play below is dedServ-guarded too. */
    }
    /* Projectile.cs 50745-50766. NewDustDirect, Color.Transparent. */
    for (n = 0; n < 15; n++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.8f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 5; n++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.5f, 2.5f);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.1f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 3; n++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             226, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.1f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (l = -1; l <= 1; l += 2) {
        for (m = -1; m <= 1; m += 2) {
            if (tr_rng_next_max(&sim->main_rand, 5, 50773u) != 0)
                continue;
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 50774u);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f,
                          gt, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            obj = gore_slot_obj(sim, slot);
            gore_mul_vel(obj, 0.2f);
            gore_mul_scale(obj, 0.65f);
            gore_add_vel(obj, (float)l * 0.5f, (float)m * 0.5f);
        }
    }
    return TR_TICK_OK;
}

static int k661_dust(tr_tick_sim_t *sim, tr_tick_vec2_t c, tr_tick_vec2_t v27, int32_t type,
                     int32_t alpha, float scale, int unit_x, float vrot, uint32_t site,
                     int32_t *out)
{
    /* Projectile.cs 51945-51987: NewDust(vector27, 40, 40, ...), then
     * position = Center + UnitY.RotatedByRandom(PI) * NextDouble() * 40 / 2
     * or Center + UnitX.RotatedByRandom(PI).RotatedBy(vrot) * 40 / 2. */
    int32_t ds = 6000;
    tr_tick_vec2_t d;
    int rc = tr_npc_dust_new(sim, v27.x, v27.y, 40, 40, type, 0.0f, 0.0f, alpha, 0, 0, 0, 0,
                             scale, &ds);

    if (out)
        *out = ds;
    if (rc != TR_TICK_OK)
        return rc;
    if (unit_x) {
        d.x = 1.0f;
        d.y = 0.0f;
        d = vec_rotated_by(vec_rotated_by_random(sim, d, 3.1415927410125732, site),
                           (double)vrot);
    } else {
        float m;

        d.x = 0.0f;
        d.y = 1.0f;
        d = vec_rotated_by_random(sim, d, 3.1415927410125732, site);
        m = (float)tr_rng_next_double(&sim->main_rand, site);
        d.x *= m;
        d.y *= m;
    }
    return tr_npc_dust_set_vec2(sim, ds, "position", c.x + d.x * 40.0f / 2.0f,
                                c.y + d.y * 40.0f / 2.0f);
}

static int k661_push(tr_tick_sim_t *sim, tr_tick_vec2_t c, int32_t ds, float m)
{
    /* dust.velocity += DirectionTo(dust.position) * m. Entity.cs 181. */
    float px = 0.0f, py = 0.0f, dx, dy, inv;
    int rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);

    if (rc != TR_TICK_OK)
        return rc;
    dx = px - c.x;
    dy = py - c.y;
    inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
    return tr_npc_dust_add_velocity(sim, ds, dx * inv * m, dy * inv * m);
}

static int ricochet_retarget(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int lift)
{
    /* FindTargetWithLineOfSight, then velocity = DirectionTo(target)
     * .SafeNormalize(-UnitY) * velocity.Length(). With lift (Chlorophyte
     * Arrow) the target is nPC.Center - UnitY * Lerp(h * 0.1, h * 0.5,
     * GetLerpValue(0, 300, Distance(nPC.Center))). Projectile.cs 14529-14560. */
    int32_t t = -1;
    int rc = tr_projectile_find_target_los(sim, proj, &t);
    const tr_tick_npc_t *n;
    float ncx, ncy, pcx, pcy, vx, vy, inv, len;

    if (rc != TR_TICK_OK || t < 0)
        return rc;
    n = &sim->npcs[t];
    ncx = n->position.x + (float)(n->width / 2);
    ncy = n->position.y + (float)(n->height / 2);
    pcx = proj->position.x + (float)(proj->width / 2);
    pcy = proj->position.y + (float)(proj->height / 2);
    if (lift) {
        float d1 = pcx - ncx, d2 = pcy - ncy;
        float dist = (float)sqrt((double)(d1 * d1 + d2 * d2));
        float lv = (dist - 0.0f) / (300.0f - 0.0f);
        float h1 = (float)n->height * 0.1f, h2 = (float)n->height * 0.5f;
        float l = h1 + (h2 - h1) * lv;

        ncx += -0.0f * l;
        ncy += -1.0f * l;
    }
    /* DirectionTo: Vector2.Normalize(dest - Center). */
    vx = ncx - pcx;
    vy = ncy - pcy;
    inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
    vx *= inv;
    vy *= inv;
    /* SafeNormalize(-Vector2.UnitY): zero or NaN gives (-0, -1). */
    if ((vx == 0.0f && vy == 0.0f) || isnan(vx) || isnan(vy)) {
        vx = -0.0f;
        vy = -1.0f;
    } else {
        inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
        vx *= inv;
        vy *= inv;
    }
    len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                               + proj->velocity.y * proj->velocity.y));
    proj->velocity.x = vx * len;
    proj->velocity.y = vy * len;
    proj->net_update = 1;
    return TR_TICK_OK;
}

static int confetti_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t ndust,
                         float dvx, float dvy, int32_t ngore, float gvx, float gvy)
{
    /* Confetti Kill burst shared by 289 (Projectile.cs 54121-54147) and the
     * Party Bullet 284 (55052-55076): NewDust Next(139, 143) at scale 1.2,
     * then Gore Next(276, 283), each with the same jitter draws. */
    int rc;
    int32_t k, m;

    for (k = 0; k < ndust; k++) {
        int32_t ds = 6000;
        int32_t dt = tr_rng_next_range(&sim->main_rand, 139, 143, 54123u);

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, dt, dvx, dvy, 0, 0, 0,
                             0, 0, 1.2f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54125u);
        rc = tr_npc_dust_add_velocity(sim, ds, (float)m * 0.01f, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54126u);
        rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, (float)m * 0.01f);
        if (rc != TR_TICK_OK)
            return rc;
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54127u);
        rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f + (float)m * 0.01f, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54128u);
        rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, 1.0f + (float)m * 0.01f);
        if (rc != TR_TICK_OK)
            return rc;
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54129u);
        rc = tr_npc_dust_add_velocity(sim, ds, (float)m * 0.05f, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54130u);
        rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, (float)m * 0.05f);
        if (rc != TR_TICK_OK)
            return rc;
        m = tr_rng_next_range(&sim->main_rand, -30, 31, 54132u);
        rc = tr_npc_dust_scale_mul(sim, ds, 1.0f + (float)m * 0.01f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < ngore; k++) {
        int32_t slot = 600;
        int32_t gt = tr_rng_next_range(&sim->main_rand, 276, 283, 54136u);
        tr_tick_gore_t *g;

        rc = gore_new(sim, proj->position.x, proj->position.y, gvx, gvy, gt, 1.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        g = gore_slot_obj(sim, slot);
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54138u);
        gore_add_vel(g, (float)m * 0.01f, 0.0f);
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54139u);
        gore_add_vel(g, 0.0f, (float)m * 0.01f);
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54140u);
        if (g)
            g->velocity[0] *= 1.0f + (float)m * 0.01f;
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54141u);
        if (g)
            g->velocity[1] *= 1.0f + (float)m * 0.01f;
        m = tr_rng_next_range(&sim->main_rand, -20, 21, 54143u);
        if (g)
            gore_mul_scale(g, 1.0f + (float)m * 0.01f);
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54144u);
        gore_add_vel(g, (float)m * 0.05f, 0.0f);
        m = tr_rng_next_range(&sim->main_rand, -50, 51, 54145u);
        gore_add_vel(g, 0.0f, (float)m * 0.05f);
    }
    return TR_TICK_OK;
}

/* Projectile.GetNextSlot. Projectile.cs 9159 region: first inactive slot of
 * the 1000 live slots, else the oldest slot. */
static int next_projectile_slot(tr_tick_sim_t *sim)
{
    int32_t i, num = 1000, n = 1000;

    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < n; i++) {
        if (!sim->projectiles[i].active) {
            num = i;
            break;
        }
    }
    if (num == 1000)
        num = tr_projectile_find_oldest(sim);
    return num;
}

/* Projectile.PrepareBombToBlow. Projectile.cs 33513-33571. ProjectileLoader
 * hook is empty. */
static int prepare_bomb_to_blow(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    (void)sim;
    proj->tile_collide = 0;
    /* type < ProjectileID.Count. Projectile.cs 33517; Count = 1022. */
    if (proj_type_ok(proj->type))
        proj->ai[1] = 0.0f;
    proj->alpha = 255;
    if (proj->type == 28 || proj->type == 37 || proj->type == 516
        || proj->type == 519) {
        tr_projectile_resize(proj, 128, 128);
        proj->damage = 100;
        proj->knock_back = 8.0f;
    } else if (proj->type == 773) {
        tr_projectile_resize(proj, 48, 96);
        proj->damage = 100;
        proj->knock_back = 8.0f;
    } else if (proj->type == 29 || proj->type == 470 || proj->type == 637) {
        tr_projectile_resize(proj, 250, 250);
        proj->damage = 250;
        proj->knock_back = 10.0f;
    } else if (proj->type == 30 || proj->type == 397 || proj->type == 517
               || proj->type == 588) {
        tr_projectile_resize(proj, 128, 128);
        proj->knock_back = 8.0f;
    } else if (proj->type == 681) {
        tr_projectile_resize(proj, 80, 80);
        proj->knock_back = 8.0f;
    } else if (proj->type == 779 || proj->type == 783 || proj->type == 862
               || proj->type == 863) {
        tr_projectile_resize(proj, 48, 48);
        proj->knock_back = 8.0f;
    } else if (proj->type == 133 || proj->type == 134 || proj->type == 135
               || proj->type == 136 || proj->type == 137 || proj->type == 138
               || proj->type == 338 || proj->type == 339 || proj->type == 930) {
        tr_projectile_resize(proj, 128, 128);
        proj->knock_back = 8.0f;
    } else if (proj->type == 794 || proj->type == 797 || proj->type == 795
               || proj->type == 798 || proj->type == 793 || proj->type == 796
               || proj->type == 808) {
        tr_projectile_resize(proj, 250, 250);
        proj->knock_back = 12.0f;
    } else if (proj->type == 776 || proj->type == 780 || proj->type == 777
               || proj->type == 781 || proj->type == 778 || proj->type == 782
               || proj->type == 803 || proj->type == 804) {
        tr_projectile_resize(proj, 128, 128);
        proj->knock_back = 12.0f;
    } else if (proj->type == 784 || proj->type == 785 || proj->type == 786
               || proj->type == 805 || proj->type == 903 || proj->type == 787
               || proj->type == 788 || proj->type == 789 || proj->type == 806
               || proj->type == 904 || proj->type == 790 || proj->type == 791
               || proj->type == 792 || proj->type == 807 || proj->type == 905
               || proj->type == 799 || proj->type == 800 || proj->type == 801
               || proj->type == 810 || proj->type == 906 || proj->type == 910
               || proj->type == 911) {
        if (proj->type == 903 || proj->type == 904 || proj->type == 905
            || proj->type == 906 || proj->type == 910 || proj->type == 911)
            proj->damage = 100;
        tr_projectile_resize(proj, 48, 48);
        proj->knock_back = 12.0f;
    } else if (proj->type == 139 || proj->type == 140 || proj->type == 141
               || proj->type == 142 || proj->type == 143 || proj->type == 144
               || proj->type == 340 || proj->type == 341) {
        tr_projectile_resize(proj, 200, 200);
        proj->knock_back = 10.0f;
    }
    return TR_TICK_OK;
}

/* Projectile.TryGettingHitByOtherPlayersExplosives.
 * Projectile.cs 57440-57446. */
static int try_getting_hit_by_other_players_explosives(
    tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (proj->owner == sim->world.my_player)
        return TR_TICK_OK;
    prepare_bomb_to_blow(sim, proj);
    return projectile_damage(sim, proj);
}

/* Projectile.SpawnWebs. Projectile.cs 50676-50707. Cobweb tile 51 in a
 * radius-6 box; the Next(5) draw runs for every inactive tile in range.
 * netMode 2 SendTileSquare is skipped (sim is single player). */
static int spawn_webs(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w = &sim->ck->world;
    int num = 6;
    int num2 = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2))
                             / 16.0f);
    int num3 = tr_f32_to_i32((proj->position.y + (float)(proj->height / 2))
                             / 16.0f);
    int num4 = num2 - num;
    int num5 = num2 + num;
    int num6 = num3 - num;
    int num7 = num3 + num;
    int i;
    int j;

    if (num4 < 1)
        num4 = 1;
    if (num5 > sim->world.max_tiles_x - 1)
        num5 = sim->world.max_tiles_x - 1;
    if (num6 < 1)
        num6 = 1;
    if (num7 > sim->world.max_tiles_y - 1)
        num7 = sim->world.max_tiles_y - 1;
    for (i = num4; i < num5; i++) {
        for (j = num6; j < num7; j++) {
            int di = i - num2;
            int dj = j - num3;

            if (di < 0)
                di = -di;
            if (dj < 0)
                dj = -dj;
            if (!tile_active_at(w, i, j)
                && tr_rng_next_max(&sim->main_rand, 5, 50699u) != 0
                && di * di + dj * dj < num * num) {
                int rc;
                int placed;

                tr_tick_dirty_bind(sim);
                rc = tr_tick_place_tile_result(sim, i, j, 51, 0, 0, -1, 0,
                                               &placed);
                tr_tick_dirty_unbind();
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag;
    int rc;
    int kill_time_left;

    /* Projectile.Kill. Projectile.cs 50708-57404. */
    if (!proj->active)
        return TR_TICK_OK;
    kill_time_left = proj->time_left; /* int num = timeLeft; Projectile.cs 50714. */
    if (proj->owner >= 0 && proj->owner < 256
        && proj->identity >= 0 && proj->identity < 1001) {
        int32_t *pid = tr_tick_proj_identity(sim, proj->owner, proj->identity);
        if (!pid)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED projectileIdentity owner %d (rows 0 and 255 kept)", proj->owner);
        *pid = -1;
    }
    proj->time_left = 0;
    flag = 1;
    if (proj_type_ok(proj->type)
        && tr_proj_sets_dont_cancel_channel_on_kill(proj->type))
        flag = 0;
    if (proj->owner == sim->world.my_player && flag) {
        rc = try_cancel_channel(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.get_good_world) {
        /* Projectile.cs 50728-50736. Non-explosive types skip both arms. */
        if (proj->ai_style == 16
            || (proj_type_ok(proj->type) && tr_proj_sets_explosive(proj->type))) {
            rc = try_getting_hit_by_other_players_explosives(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.net_mode != 1 && proj->type == 472) {
            rc = spawn_webs(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.net_mode != 1 && proj->type == 99) {
            /* BoulderExplosion Projectile.cs 50662-50674. */
            int32_t num = tr_rng_next_range(&sim->main_rand, 2, 5, 50735u);
            int32_t bi;

            for (bi = 0; bi < num; bi++) {
                float vx = (float)tr_rng_next_double(&sim->main_rand, 50667u)
                    - 0.5f;
                float vy = -(float)tr_rng_next_double(&sim->main_rand, 50667u)
                    / 2.0f;
                float len = sqrtf(vx * vx + vy * vy);
                int32_t num3 = (int32_t)((double)proj->damage * 0.75);
                int32_t pslot;

                rc = tr_projectile_new(sim,
                                       proj->position.x
                                           + (float)(proj->width / 2),
                                       proj->position.y
                                           + (float)(proj->height / 2),
                                       vx / len * 8.0f, vy / len * 8.0f,
                                       1005, num3, 0.0f,
                                       sim->world.my_player, 0.0f, 0.0f,
                                       0.0f, &pslot);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->projectiles[pslot].time_left = 300;
            }
        }
    }
    if (proj->type == 14) {
        /* Projectile.cs 55112-55114. Sound skipped under dedServ. */
        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 166) {
        /* Snowball. Projectile.cs 54257-54264. Sound skipped. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 76, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.25f),
                                              -(proj->old_velocity.y * 0.25f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 240 || proj->type == 162) {
        /* Cannonball blast. Projectile.cs 54992-55036 (240) and 54946-54990
         * (162, the wired cannon: a 128 box). */
        int32_t k;
        static const float gd[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f },
                                        { 1.0f, -1.0f }, { -1.0f, -1.0f } };

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 4; k++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 55010u);

            rc = tr_npc_gore_new_muladd(sim, proj->position.x, proj->position.y, gt,
                                        0.4f, gd[k][0], gd[k][1]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = proj->type == 162 ? 128 : 96;
        proj->height = proj->type == 162 ? 128 : 96;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 662 || proj->type == 685) {
        /* Etherian javelin. Projectile.cs 51497-51515. Sound skipped. */
        float ovx = proj->old_velocity.x, ovy = proj->old_velocity.y;
        float nx = 0.0f, ny = 0.0f, px, py;
        int32_t k;

        if (!((ovx == 0.0f && ovy == 0.0f) || isnan(ovx) || isnan(ovy))) {
            float inv = 1.0f / (float)sqrt((double)(ovx * ovx + ovy * ovy));

            nx = ovx * inv;
            ny = ovy * inv;
        }
        px = proj->position.x + nx * 16.0f;
        py = proj->position.y + ny * 16.0f;
        for (k = 0; k < 16; k++) {
            if (tr_rng_next_max(&sim->main_rand, 2, 51501u) == 0) {
                px -= nx * 8.0f;
                py -= ny * 8.0f;
                continue;
            }
            {
                int32_t ds = 6000;
                float dx = 0.0f, dy = 0.0f;

                rc = tr_npc_dust_new(sim, px, py, proj->width, proj->height, 11, 0.0f, 0.0f,
                                     0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &dx, &dy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(
                        sim, ds, "position",
                        (dx + (proj->position.x + (float)(proj->width / 2))) / 2.0f,
                        (dy + (proj->position.y + (float)(proj->height / 2))) / 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, ovx * 0.4f, ovy * 0.4f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            px -= nx * 8.0f;
            py -= ny * 8.0f;
        }
    } else if (proj->type == 682) {
        /* Lightning bug zap. Projectile.cs 53200-53209. */
        int32_t k;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        for (k = 0; k < 22; k++) {
            int32_t ds = 6000;
            float px, py;

            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 272, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.6f, 1.6f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (cx - px) * 0.5f,
                                          py + (cy - py) * 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 675) {
        /* Dark Mage bolt. Projectile.cs 52427-52438. */
        static const int32_t k_dt[8] = { 27, 242, 73, 72, 71, 255, 255, 255 };
        int32_t k;

        for (k = 0; k < 40; k++) {
            int32_t dt = k_dt[tr_rng_next_max(&sim->main_rand, 8, 52429u)];
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.25f + (float)tr_rng_next_double(&sim->main_rand,
                                                                           52432u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 645) {
        /* Lunar Flare. Projectile.cs 51804-51829. */
        const tr_world_t *w = &sim->ck->world;
        int32_t tx = tr_f32_to_i32(proj->position.x) / 16, ty = tr_f32_to_i32(proj->position.y) / 16;
        int32_t k;
        int solid = 0;

        if (tx >= 0 && ty >= 0 && tx < w->width && ty < w->height) {
            size_t id = tr_tile_id(w, tx, ty);
            int32_t t = (int32_t)w->tile_type[id];
            uint32_t bits = w->state[id].bits;

            solid = (bits & TR_STATE_ACTIVE) && t >= 0 && t < 699 && sim->world.tile_solid[t]
                && !sim->world.tile_solid_top[t] && !(bits & TR_STATE_HALF_BLOCK)
                && (bits & TR_STATE_SLOPE_MASK) == 0 && !(bits & TR_STATE_ACTUATED);
        }
        for (k = 0; k < 4; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 4; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 229, 0.0f, 0.0f, 0, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc == TR_TICK_OK && solid)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 229, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK && solid)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            float gx = (float)(proj->width * tr_rng_next_max(&sim->main_rand, 100, 51822u)) / 100.0f;
            float gy = (float)(proj->height * tr_rng_next_max(&sim->main_rand, 100, 51822u))
                / 100.0f;
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 51822u);
            int32_t gs = 600;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_gore_new_slot(sim, proj->position.x + gx - 10.0f,
                                      proj->position.y + gy - 10.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            vx *= 0.3f;
            vy *= 0.3f;
            vx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 51825u) * 0.05f;
            vy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 51826u) * 0.05f;
            rc = tr_npc_gore_set_vec2(sim, gs, "velocity", vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 616) {
        /* Vortex Beater rocket. Projectile.cs 53357-53386. Sound skipped. */
        int32_t k;

        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 80;
        proj->height = 80;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        for (k = 0; k < 4; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 40; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 229, 0.0f, 0.0f, 200, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 229, 0.0f, 0.0f, 200, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            float gx = (float)(proj->width * tr_rng_next_max(&sim->main_rand, 100, 53378u)) / 100.0f;
            float gy = (float)(proj->height * tr_rng_next_max(&sim->main_rand, 100, 53378u))
                / 100.0f;
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 53378u);
            int32_t gs = 600;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_gore_new_slot(sim, proj->position.x + gx - 10.0f,
                                      proj->position.y + gy - 10.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            vx *= 0.3f;
            vy *= 0.3f;
            vx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 53381u) * 0.05f;
            vy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 53382u) * 0.05f;
            rc = tr_npc_gore_set_vec2(sim, gs, "velocity", vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 651) {
        /* Grand Design wire kite, Projectile.cs 51777-51786: released (not
         * cancelled), the mass wire operation from ai to the kite's tile in
         * WiresUI.Settings.ToolMode (Red on a tape). */
        if (proj->local_ai[0] == 1.0f && proj->owner == sim->world.my_player) {
            int32_t psx = tr_f32_to_i32(proj->ai[0]), psy = tr_f32_to_i32(proj->ai[1]);
            int32_t pex = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) >> 4;
            int32_t pey = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) >> 4;
            rc = tr_wiring_mass_wire_operation(sim, psx, psy, pex, pey,
                                               &sim->players[proj->owner], 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 634 || proj->type == 635) {
        /* Nebula Arcanum. Projectile.cs 51717-51770. Sound skipped. */
        static const int32_t k_sel5[5] = { 242, 73, 72, 71, 255 };
        static const int32_t k_sel3[3] = { 242, 59, 88 };
        int32_t num121 = k_sel5[tr_rng_next_max(&sim->main_rand, 5, 51718u)];
        int32_t num122 = 255, num123 = 255, k;
        float num125 = 1.7f, num126 = 0.8f, num127 = 2.0f;
        float r25 = proj->rotation - 1.57079637f;
        float len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                         + proj->velocity.y * proj->velocity.y));
        float v26x = (float)cos((double)r25) * len * (float)(proj->extra_updates + 1);
        float v26y = (float)sin((double)r25) * len * (float)(proj->extra_updates + 1);
        float vrot = vec_to_rotation(proj->velocity);
        tr_tick_vec2_t c, d;

        (void)num121;
        if (proj->type == 635) {
            num122 = 88;
            num123 = 88;
            num121 = k_sel3[tr_rng_next_max(&sim->main_rand, 3, 51730u)];
            num125 = 3.7f;
            num126 = 1.5f;
            num127 = 2.2f;
            v26x *= 0.5f;
            v26y *= 0.5f;
        }
        tr_projectile_resize(proj, 50, 50);
        proj->max_penetrate = -1;
        proj->penetrate = -1;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 40; k++) {
            int32_t ds = 6000;
            float m;

            num121 = k_sel5[tr_rng_next_max(&sim->main_rand, 5, 51745u)];
            if (proj->type == 635)
                num121 = k_sel3[tr_rng_next_max(&sim->main_rand, 3, 51747u)];
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, num121, 0.0f, 0.0f, 200, 0, 0, 0, 0, num125, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            c = entity_center(proj->position, proj->width, proj->height);
            d.x = 0.0f;
            d.y = 1.0f;
            d = vec_rotated_by_random(sim, d, 3.1415927410125732, 51750u);
            m = (float)tr_rng_next_double(&sim->main_rand, 51750u);
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      c.x + d.x * m * (float)proj->width / 2.0f,
                                      c.y + d.y * m * (float)proj->width / 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
            m = (float)tr_rng_next_double(&sim->main_rand, 51755u);
            rc = tr_npc_dust_add_velocity(sim, ds, v26x * m, v26y * m);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, num122, 0.0f, 0.0f, 100, 0, 0, 0, 0, num126, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            d.x = 0.0f;
            d.y = 1.0f;
            d = vec_rotated_by_random(sim, d, 3.1415927410125732, 51757u);
            m = (float)tr_rng_next_double(&sim->main_rand, 51757u);
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      c.x + d.x * m * (float)proj->width / 2.0f,
                                      c.y + d.y * m * (float)proj->width / 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK) /* Color.Crimson * 0.5f. */
                rc = tr_npc_dust_set_color(sim, ds, "color", 110, 10, 30, 127);
            if (rc != TR_TICK_OK)
                return rc;
            m = (float)tr_rng_next_double(&sim->main_rand, 51764u);
            rc = tr_npc_dust_add_velocity(sim, ds, v26x * m, v26y * m);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;
            float m;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, num123, 0.0f, 0.0f, 0, 0, 0, 0, 0, num127, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            c = entity_center(proj->position, proj->width, proj->height);
            d.x = 1.0f;
            d.y = 0.0f;
            d = vec_rotated_by(vec_rotated_by_random(sim, d, 3.1415927410125732, 51769u),
                               (double)vrot);
            /* FNA Vector2 / 3f multiplies by the reciprocal. */
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      c.x + d.x * (float)proj->width * (1.0f / 3.0f),
                                      c.y + d.y * (float)proj->width * (1.0f / 3.0f));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
            m = 0.6f + 0.6f * (float)tr_rng_next_double(&sim->main_rand, 51774u);
            rc = tr_npc_dust_add_velocity(sim, ds, v26x * m, v26y * m);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 710) {
        /* Projectile.cs 51364-51391. Sound skipped. */
        tr_tick_vec2_t c, d;
        int32_t k;
        float m, vrot = vec_to_rotation(proj->velocity);

        proj->ai[1] = -1.0f;
        tr_projectile_resize(proj, 40, 40);
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 12; k++) {
            int32_t ds = 6000;
            int big = k >= 2;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, big ? 6 : 31, 0.0f, 0.0f, big ? 0 : 100, 0, 0, 0,
                                 0, big ? 2.5f : 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            c = entity_center(proj->position, proj->width, proj->height);
            d.x = 0.0f;
            d.y = 1.0f;
            d = vec_rotated_by_random(sim, d, 3.1415927410125732, big ? 51378u : 51373u);
            m = (float)tr_rng_next_double(&sim->main_rand, big ? 51378u : 51373u);
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      c.x + d.x * m * (float)proj->width / 2.0f,
                                      c.y + d.y * m * (float)proj->width / 2.0f);
            if (rc == TR_TICK_OK && big)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK && big)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            c = entity_center(proj->position, proj->width, proj->height);
            d.x = 1.0f;
            d.y = 0.0f;
            d = vec_rotated_by(vec_rotated_by_random(sim, d, 3.1415927410125732, 51386u),
                               (double)vrot);
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      c.x + d.x * (float)proj->width / 2.0f,
                                      c.y + d.y * (float)proj->width / 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 711) {
        /* Betsy's Wrath. Projectile.cs 51392-51497. Sound skipped. */
        int32_t k, q;

        for (k = 0; k < 20 / 2; k += 2) {
            rc = kill_686_trail(sim, proj, k, 2, 0, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 10; k < 20; k += 2) {
            rc = kill_686_trail(sim, proj, k, 2, 1, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 5; k < 20; k++) {
            rc = kill_686_trail(sim, proj, k, 1, 2, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (q = 0; q < 40; q++) {
            int32_t ds = 6000;

            if (tr_rng_next_max(&sim->main_rand, 3, 51461u) == 0)
                continue;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, q < 20 ? 228 : 55, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.25f + (float)tr_rng_next_double(&sim->main_rand,
                                                                           51465u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 6.0f, 6.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK && q >= 20)
                rc = tr_npc_dust_set_color(sim, ds, "color", 0, 0, 220, 128);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player) {
            tr_projectile_resize(proj, 140, 140);
            proj->penetrate = -1;
            proj->uses_local_npc_immunity = 1;
            proj->local_npc_hit_cooldown = -1;
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 661) {
        /* Projectile.cs 51937-51994. Sound skipped. */
        tr_tick_vec2_t c, v27;
        int32_t k;
        float vrot;

        tr_projectile_resize(proj, 160, 160);
        proj->max_penetrate = -1;
        proj->penetrate = -1;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        c = entity_center(proj->position, proj->width, proj->height);
        v27.x = c.x + 1.0f * -20.0f;
        v27.y = c.y + 1.0f * -20.0f;
        vrot = vec_to_rotation(proj->velocity);
        for (k = 0; k < 4; k++) {
            rc = k661_dust(sim, c, v27, 240, 100, 1.5f, 0, vrot, 51945u, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 20; k++) {
            int32_t ds;
            float m;

            rc = k661_dust(sim, c, v27, 62, 200, 3.7f, 0, vrot, 51950u, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
            m = 2.0f + (float)tr_rng_next_double(&sim->main_rand, 51956u) * 4.0f;
            rc = k661_push(sim, c, ds, m);
            if (rc != TR_TICK_OK)
                return rc;
            rc = k661_dust(sim, c, v27, 62, 100, 1.5f, 0, vrot, 51958u, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK) /* Color.Crimson * 0.5f. */
                rc = tr_npc_dust_set_color(sim, ds, "color", 110, 10, 30, 127);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = k661_push(sim, c, ds, 8.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 20; k++) {
            int32_t ds;

            rc = k661_dust(sim, c, v27, 62, 0, 2.7f, 1, vrot, 51972u, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc == TR_TICK_OK)
                rc = k661_push(sim, c, ds, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 70; k++) {
            int32_t ds;

            rc = k661_dust(sim, c, v27, 240, 0, 1.5f, 1, vrot, 51983u, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc == TR_TICK_OK)
                rc = k661_push(sim, c, ds, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type >= 424 && proj->type <= 426) {
        /* Meteor Staff. Projectile.cs 53518-53563. Sound skipped. */
        static const int32_t k_dt[3] = { 6, 259, 158 };
        int32_t k;

        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = (int32_t)(128.0f * proj->scale);
        proj->height = (int32_t)(128.0f * proj->scale);
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        for (k = 0; k < 8; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 32; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 2; k++) {
            /* position + (w * Next(100) / 100, h * Next(100) / 100) - 10, then
             * Next(61, 64); velocity * 0.3 + Next(-10, 11) * 0.05 each. */
            float gx = (float)(proj->width * tr_rng_next_max(&sim->main_rand, 100, 53538u)) / 100.0f;
            float gy = (float)(proj->height * tr_rng_next_max(&sim->main_rand, 100, 53538u))
                / 100.0f;
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 53538u);
            int32_t gs = 600;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_gore_new_slot(sim, proj->position.x + gx - 10.0f,
                                      proj->position.y + gy - 10.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            vx *= 0.3f;
            vy *= 0.3f;
            vx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 53541u) * 0.05f;
            vy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 53542u) * 0.05f;
            rc = tr_npc_gore_set_vec2(sim, gs, "velocity", vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player) {
            proj->local_ai[1] = -1.0f;
            proj->max_penetrate = 0;
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 5; k++) {
            int32_t dt = k_dt[tr_rng_next_max(&sim->main_rand, 3, 53551u)];
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 2.5f * (float)proj->direction, -2.5f, 0, 0, 0,
                                 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.4f, 2.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_plus(sim, ds,
                                            (float)tr_rng_next_double(&sim->main_rand, 53557u));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 811 || proj->type == 814) {
        /* Projectile.cs 52410-52417. */
        int32_t k;

        for (k = 0; k < 30; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.25f + (float)tr_rng_next_double(&sim->main_rand,
                                                                           52413u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 819) {
        /* Projectile.cs 52418-52425. Sound skipped. */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.0f + (float)tr_rng_next_double(&sim->main_rand,
                                                                          52421u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 337) {
        /* Blizzard Staff shard. Projectile.cs 54684-54690. Sound skipped. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 197, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 660) {
        /* Projectile.cs 55139-55153. Sound skipped. */
        int32_t n688, k;

        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        n688 = tr_rng_next_range(&sim->main_rand, 4, 10, 55142u);
        for (k = 0; k < n688; k++) {
            int32_t ds = 6000;
            float vx, vy, f;

            rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                                 proj->position.y + (float)(proj->height / 2), 0, 0, 180, 0.0f,
                                 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.6f, 1.6f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.0f);
            if (rc != TR_TICK_OK)
                return rc;
            f = (float)tr_rng_next_double(&sim->main_rand, 55148u) * 2.0f - 1.0f;
            vx = -proj->velocity.x * f * 0.5f;
            vy = -proj->velocity.y * f * 0.5f;
            rc = tr_npc_dust_add_velocity(sim, ds, vx, vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 587) {
        /* Paintball. Projectile.cs 52358-52375. Sound skipped. */
        uint8_t cr, cg, cb;
        int32_t k;

        tr_projectile_hsl_full_sat_half_lum(proj->ai[1], &cr, &cg, &cb);
        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 76, 0.0f, 0.0f, 0, cr, cg, cb, 200, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.9f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.3f),
                                              -(proj->old_velocity.y * 0.3f));
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                                 proj->width - 8, proj->height - 8, 76, 0.0f, 0.0f, 0, cr, cg, cb,
                                 200, 1.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 378) {
        /* Spider egg. Projectile.cs 53865-53871. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 30, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 53868u) == 0)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 304) {
        /* Vampire Knives. Projectile.cs 53963-53971. */
        int32_t k;

        for (k = 0; k < 3; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 182, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.8f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.3f),
                                              -(proj->old_velocity.y * 0.3f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 265 || proj->type == 355) {
        /* Projectile.cs 53943-53962. */
        int32_t k;

        for (k = 0; k < 15; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, proj->type == 265 ? 163 : 205, 0.0f, 0.0f, 100, 0,
                                 0, 0, 0, 1.2f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.3f),
                                              -(proj->old_velocity.y * 0.3f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 349) {
        /* Ice Queen's frost wave. Projectile.cs 53772-53780. Sound skipped. */
        int32_t k;

        for (k = 0; k < 3; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 76, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.7f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 345 || proj->type == 336) {
        /* Everscream needle / 336. Projectile.cs 53667-53673. */
        int32_t k;

        for (k = 0; k < 6; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 196, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", proj->scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 346) {
        /* Everscream ornament. Projectile.cs 53834-53843. Sound skipped. */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, proj->ai[1] == 1.0f ? 4 : 10, 0.0f, 0.0f, 0, 0, 0,
                                 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 686) {
        /* Betsy's fireball. Projectile.cs 52479-52551; the impact sound at
         * 51350 is presentation. oldPos has 20 entries (TrailCacheLength). */
        int32_t k, q;

        for (k = 0; k < 20 / 2; k += 2) {
            rc = kill_686_trail(sim, proj, k, 3, 0, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 10; k < 20; k += 2) {
            rc = kill_686_trail(sim, proj, k, 2, 1, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 5; k < 20; k++) {
            rc = kill_686_trail(sim, proj, k, 1, 2, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (q = 0; q < 30; q++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 228, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.25f + (float)tr_rng_next_double(&sim->main_rand,
                                                                           52546u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 6.0f, 6.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 671) {
        /* Drakin shot. Projectile.cs 52398-52409. */
        int32_t k;

        for (k = 0; k < 30; k++) {
            int32_t dt = tr_rng_next_max(&sim->main_rand, 3, 52400u) == 2 ? 62 : 27;
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.25f + (float)tr_rng_next_double(&sim->main_rand,
                                                                           52403u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 676) {
        /* Ogre spit. Projectile.cs 52439-52477. */
        static const int32_t k_gt[4] = { 1024, 1025, 1026, 1026 };
        static const int32_t k_gn[4] = { 10, 10, 10, 20 };
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t k, g;

        for (k = 0; k < 120; k++) {
            int32_t dt = tr_rng_next_max(&sim->main_rand, 2, 52441u) == 0 ? 4 : 256;
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         0.8f + (float)tr_rng_next_double(&sim->main_rand,
                                                                          52443u) * 0.6f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 4.5f, 4.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK && vy > 0.0f)
                rc = tr_npc_dust_scale_velocity(sim, ds, -0.5f, -0.5f);
            if (rc == TR_TICK_OK && tr_npc_dust_get_type(sim, ds) == 4)
                rc = tr_npc_dust_set_color(sim, ds, "color", 80, 170, 40, 120);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (g = 0; g < 4; g++) {
            /* MathHelper.Lerp(-s, s, NextFloat()), -NextFloat() * vy. */
            float span = g == 3 ? 0.5f : 5.0f;
            float up = g == 3 ? 2.0f : 5.0f;

            for (k = 0; k < k_gn[g]; k++) {
                int32_t gs = 600;
                float a = (float)tr_rng_next_double(&sim->main_rand, 52459u);
                float b = (float)tr_rng_next_double(&sim->main_rand, 52459u);

                rc = tr_npc_gore_new_slot(sim, cx, cy, -span + (span - -span) * a,
                                          (0.0f - b) * up, k_gt[g], 1.0f, &gs);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (sim->world.net_mode != 2) {
            int32_t mp = sim->world.my_player;

            if (mp >= 0 && mp < TR_TICK_SIM_PLAYER_CAP) {
                tr_tick_player_t *pl = &sim->players[mp];
                float dx = pl->position.x + (float)(pl->width / 2) - cx;
                float dy = pl->position.y + (float)(pl->height / 2) - cy;

                if (!pl->dead && pl->active && (float)sqrt((double)(dx * dx + dy * dy)) < 300.0f
                    && !pl->creative_god_mode) {
                    rc = tr_player_add_buff(sim, pl, 197, 900, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    } else if (proj->type == 681) {
        /* Etherian goblin bomb. Projectile.cs 51624-51679. Sound skipped. */
        int32_t k;
        static const float gd[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f },
                                        { 1.0f, -1.0f }, { -1.0f, -1.0f } };

        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 22;
        proj->height = 22;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 4; k++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 51663u);

            rc = tr_npc_gore_new_muladd(sim, proj->position.x, proj->position.y, gt,
                                        0.4f, gd[k][0], gd[k][1]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 80;
        proj->height = 80;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 501) {
        /* Dr. Man Fly's flask bursts. Projectile.cs 52576-52621: grow the
         * hitbox by 20, dust, five gas gores, grow by 40 more, Damage. */
        int32_t k;
        int32_t num264 = 20;

        proj->position.x -= (float)num264;
        proj->position.y -= (float)num264;
        proj->width += num264 * 2;
        proj->height += num264 * 2;
        num264 += 20;
        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                 proj->width, proj->height, 188, 0.0f, 0.0f, 100,
                                 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 5; k++) {
            float gx = proj->position.x
                + (float)tr_rng_next_max(&sim->main_rand, proj->width, 52591u);
            float gy = proj->position.y
                + (float)tr_rng_next_max(&sim->main_rand, proj->height, 52591u);
            int32_t gt = tr_rng_next_range(&sim->main_rand, 435, 438, 52591u);
            float dvx = k == 0 || k == 2 ? 1.0f : -1.0f;
            float dvy = k == 0 || k == 1 ? 1.0f : -1.0f;

            rc = tr_npc_gore_new_flask(sim, gx, gy, gt, dvx, dvy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->position.x -= (float)num264;
        proj->position.y -= (float)num264;
        proj->width += num264 * 2;
        proj->height += num264 * 2;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 518) {
        /* Coin portal: no Kill visual arm (critters lane). */
    } else if (proj->type == 572) {
        /* Salamander spit. Projectile.cs 52376-52385 (critters lane). */
        int k;
        for (k = 0; k < 15; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                 proj->width, proj->height, 40, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          (proj->position.x + (float)(proj->width / 2)
                                           + proj->position.x) / 2.0f,
                                          (proj->position.y + (float)(proj->height / 2)
                                           + proj->position.y) / 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 55 || proj->type == 719) {
        /* Projectile.cs 54723-54728 (critters lane): five dust 18, scale
         * 1.5, noGravity on each returned slot (the culled dummy too). */
        int k;
        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                 proj->width, proj->height, 18, 0.0f, 0.0f, 0,
                                 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (tr_projectile_style16_supported_type(proj->type)) {
        rc = kill_style16_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = kill_explode_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 3 || proj->type == 48 || proj->type == 54 || proj->type == 599
               || proj->type == 909) {
        /* Projectile.cs 54789-54793. Sound skipped under dedServ. Real
         * Dust.NewDust (off-screen it returns before any RNG). */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 1, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 0, 0, 0, 0, 0, 0.75f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 41) {
        /* Hellfire Arrow blast. Projectile.cs 55359-55394. Sound skipped. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 2; k++) {
            int32_t gs = 600;
            tr_tick_gore_t *g;
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 55374u);
            int32_t gx, gy;

            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            g = gore_slot_obj(sim, gs);
            gore_mul_vel(g, 0.4f);
            gx = tr_rng_next_range(&sim->main_rand, -10, 11, 55377u);
            gore_add_vel(g, (float)gx * 0.1f, 0.0f);
            gy = tr_rng_next_range(&sim->main_rand, -10, 11, 55378u);
            gore_add_vel(g, 0.0f, (float)gy * 0.1f);
        }
        if (proj->owner == sim->world.my_player) {
            proj->penetrate = -1;
            proj->position.x += (float)(proj->width / 2);
            proj->position.y += (float)(proj->height / 2);
            proj->width = 64;
            proj->height = 64;
            proj->position.x -= (float)(proj->width / 2);
            proj->position.y -= (float)(proj->height / 2);
            rc = tr_projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 117 || proj->type == 51 || proj->type == 267
               || proj->type == 172 || proj->type == 4 || proj->type == 5) {
        /* Arrow / seed Kill dust. Projectile.cs 54251-54256 (117), 54729-54734
         * (51), 54757-54762 (172), 54801-54806 (4), 54807-54825 (5). Sound
         * skipped. */
        int32_t k, n = proj->type == 51 || proj->type == 267 ? 5 : proj->type == 117 || proj->type == 4 ? 10
            : proj->type == 172 ? 20 : 60;

        for (k = 0; k < n; k++) {
            int32_t ds = 6000;

            if (proj->type == 117)
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 26, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            else if (proj->type == 51 || proj->type == 267)
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 0, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0.7f, &ds);
            else if (proj->type == 172)
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 135, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            else if (proj->type == 4)
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 14, 0.0f, 0.0f, 150, 0, 0, 0, 0, 1.1f, &ds);
            else {
                int32_t pick = tr_rng_next_max(&sim->main_rand, 3, 54812u);

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, pick == 0 ? 15 : pick == 1 ? 57 : 58,
                                     proj->velocity.x * 0.5f, proj->velocity.y * 0.5f, 150, 0,
                                     0, 0, 0, 1.5f, &ds);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 1006) {
        /* Shimmer Arrow. Projectile.cs 55124-55137: HitTiles, sound skipped,
         * one NextFloat, then ParticleOrchestrator.Spawn_ShimmerArrow
         * (netMode 0; ParticleOrchestrator.cs 390-459). The sparkles are
         * presentation; i == 0 makes two real NewDustPerfect 306 per num4. */
        int32_t i;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        (void)rng_next_float(sim, 55127u);
        /* Dedicated server skips SpawnParticlesDirect (ParticleOrchestrator.cs 59). */
        for (i = 0; i < 2 && !tr_tick_particle_server(sim); i++) {
            float nfd = (float)tr_rng_next_double(&sim->main_rand, 394u) * 2.0f - 1.0f;
            float num2 = 6.28318548f * nfd * 0.05f;
            uint8_t cr, cg, cb;
            float num4;

            tr_projectile_hsl_to_rgb(rng_next_float(sim, 395u), 1.0f, 0.5f, &cr, &cg, &cb);
            if (i != 0)
                continue;
            for (num4 = 0.0f; num4 < 4.0f; num4 += 1.0f) {
                float ang = 1.57079637f * num4 + num2;
                float v2x = (float)cos((double)ang) * 4.0f;
                float v2y = (float)sin((double)ang) * 4.0f;
                int32_t side;

                for (side = 0; side < 2; side++) {
                    float r = (float)tr_rng_next_double(&sim->main_rand, 447u) * 2.0f - 1.0f;
                    tr_tick_vec2_t rv = tr_rotated_by(v2x, v2y,
                                                      (double)(r * 6.28318548f * 0.025f));
                    float m = rng_next_float(sim, 447u);
                    int32_t ds = 6000;

                    if (side == 1) {
                        rv.x = -rv.x;
                        rv.y = -rv.y;
                    }
                    rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 306, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                         1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rv.x * m, rv.y * m);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.4f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.2f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_color(sim, ds, "color", cr, cg, cb, 127);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    } else if (proj->type == 485) {
        /* Hellwing bat. Projectile.cs 52849-52856. */
        int32_t k;

        for (k = 0; k < 15; k++) {
            int32_t ds = 6000;
            int32_t m;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
            m = tr_rng_next_range(&sim->main_rand, 20, 60, 52853u);
            rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * (float)m * 0.01f),
                                          -(proj->old_velocity.y * (float)m * 0.01f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 469) {
        /* Bee Arrow. Projectile.cs 55463-55485. beeType / beeDamage / beeKB
         * Player.cs 10131-10155, evaluated in argument order. */
        if (proj->owner == sim->world.my_player && proj->owner >= 0
            && proj->owner < TR_TICK_SIM_PLAYER_CAP) {
            tr_tick_player_t *bp = &sim->players[proj->owner];
            float nx = proj->old_velocity.x, ny = proj->old_velocity.y;
            float inv = 1.0f / sqrtf(nx * nx + ny * ny);
            int32_t k;

            /* Vector2.Normalize multiplies by 1 / length; then * 8. */
            nx = nx * inv * 8.0f;
            ny = ny * inv * 8.0f;
            for (k = 0; k < 6; k++) {
                float bx, by, bvx, bvy, bkb;
                int32_t btype, bdmg, ps = 1000;
                size_t pk = (size_t)(proj - sim->projectiles);

                if (k % 2 == 1 && tr_rng_next_max(&sim->main_rand, 3, 55468u) != 0)
                    continue;
                bvx = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 55473u) * 0.01f;
                bvy = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 55474u) * 0.01f;
                bx = proj->position.x - nx * (float)k;
                by = proj->position.y - ny * (float)k;
                bvx += proj->old_velocity.x / 6.0f;
                bvy += proj->old_velocity.y / 6.0f;
                if (bp->strong_bees && tr_rng_next_max(&sim->main_rand, 2, 10133u) == 0) {
                    bp->make_strong_bee = 1;
                    btype = 566;
                } else {
                    bp->make_strong_bee = 0;
                    btype = 181;
                }
                if (bp->make_strong_bee)
                    bdmg = proj->damage / 3 + tr_rng_next_range(&sim->main_rand, 1, 4, 10145u);
                else
                    bdmg = proj->damage / 3 + tr_rng_next_max(&sim->main_rand, 2, 10147u);
                bkb = bp->make_strong_bee ? 0.5f + 0.0f * 1.1f : 0.0f;
                rc = tr_projectile_new(sim, bx, by, bvx, bvy, btype, bdmg, bkb,
                                       sim->world.my_player, 0.0f, 0.0f, 0.0f, &ps);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                    /* GetProjectileSource_FromThis stacks crit / armor pen
                     * (Projectile.TML.cs 143-159); magic = false, ranged =
                     * true sets DamageType Ranged; penetrate = 2. */
                    sim->projectiles[ps].crit += proj->crit;
                    sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                    sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                    sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                    sim->proj_damage_class[ps] = (int8_t)TR_DAMAGE_CLASS_RANGED;
                    sim->projectiles[ps].penetrate = 2;
                }
            }
        }
    } else if (proj->type == 183) {
        /* Beenade. Projectile.cs 55485-55520. Sound skipped. */
        static const float gd[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f }, { 1.0f, -1.0f },
                                        { -1.0f, -1.0f } };
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 4; k++) {
            int32_t gs = 600;
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 55493u);
            float gx, gy;

            rc = tr_npc_gore_new_slot(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt,
                                      1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", (gx + gd[k][0]) * 0.3f,
                                          (gy + gd[k][1]) * 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player && proj->owner >= 0
            && proj->owner < TR_TICK_SIM_PLAYER_CAP) {
            tr_tick_player_t *bp = &sim->players[proj->owner];
            size_t pk = (size_t)(proj - sim->projectiles);
            int32_t n = tr_rng_next_range(&sim->main_rand, 15, 25, 55514u);

            for (k = 0; k < n; k++) {
                float bvx = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 55516u) * 0.02f;
                float bvy = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 55517u) * 0.02f;
                int32_t btype, bdmg, ps = -1;
                float bkb;

                /* beeType / beeDamage / beeKB in argument order. Player.cs
                 * 10131-10155. */
                if (bp->strong_bees && tr_rng_next_max(&sim->main_rand, 2, 10133u) == 0) {
                    bp->make_strong_bee = 1;
                    btype = 566;
                } else {
                    bp->make_strong_bee = 0;
                    btype = 181;
                }
                if (bp->make_strong_bee)
                    bdmg = proj->damage + tr_rng_next_range(&sim->main_rand, 1, 4, 10145u);
                else
                    bdmg = proj->damage + tr_rng_next_max(&sim->main_rand, 2, 10147u);
                bkb = bp->make_strong_bee ? 0.5f + 0.0f * 1.1f : 0.0f;
                rc = tr_projectile_new(sim, proj->position.x, proj->position.y, bvx, bvy, btype,
                                       bdmg, bkb, sim->world.my_player, 0.0f, 0.0f, 0.0f, &ps);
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
    } else if (proj->type == 261) {
        rc = tr_projectile_ai_style_014_kill_261(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 483) {
        /* Seedler Nut. Projectile.cs 52866-52964. */
        rc = kill_483(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 478) {
        /* Cursed Dart. Projectile.cs 54735-54738. */
        if (proj->owner == sim->world.my_player) {
            int32_t ps = -1, pk = (int32_t)(proj - sim->projectiles);

            rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2),
                                   proj->position.y + (float)(proj->height / 2), 0.0f, 0.0f, 480,
                                   (int32_t)((double)proj->damage * 0.8),
                                   proj->knock_back * 0.5f, proj->owner, 0.0f, 0.0f, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                sim->projectiles[ps].crit += proj->crit;
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
            }
        }
    } else if (proj->type == 477 || proj->type == 479) {
        /* Crystal / Ichor Dart. Projectile.cs 54739-54744: the dust loop is
         * empty, then Collision.HitTiles. */
        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 311) {
        /* Candy Corn. Projectile.cs 53872-53880. */
        int32_t k;

        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 189, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.85f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.5f,
                                              proj->velocity.y * 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 312) {
        /* Jack 'O Lantern. Projectile.cs 55905-55963. Sound skipped. */
        static const float k_s[4][2] = { { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
        int32_t k, j;

        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 22;
        proj->height = 22;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        for (k = 0; k < 30; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 3.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 7.0f, 7.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 2; k++) {
            float m = k == 1 ? 0.8f : 0.4f;

            for (j = 0; j < 4; j++) {
                int32_t gs = 600;
                int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 55928u);
                tr_tick_gore_t *g;

                rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f, &gs);
                if (rc != TR_TICK_OK)
                    return rc;
                g = gore_slot_obj(sim, gs);
                gore_mul_vel(g, m);
                gore_add_vel(g, k_s[j][0], k_s[j][1]);
            }
        }
        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 128;
        proj->height = 128;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        rc = tr_projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 246) {
        /* Stynger bolt. Projectile.cs 56496-56542. Sound skipped. */
        int32_t k, gs = 600, gt;
        float gx, gy;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.9f, 0.9f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56514u);
        rc = tr_npc_gore_new_slot(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f,
                                  &gs);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
        if (rc != TR_TICK_OK)
            return rc;
        gx *= 0.3f;
        gy *= 0.3f;
        gx += (float)tr_rng_next_range(&sim->main_rand, -1, 2, 56517u);
        gy += (float)tr_rng_next_range(&sim->main_rand, -1, 2, 56518u);
        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gx, gy);
        if (rc != TR_TICK_OK)
            return rc;
        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 150;
        proj->height = 150;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        proj->penetrate = -1;
        proj->max_penetrate = 0;
        rc = tr_projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->owner == sim->world.my_player) {
            int32_t n = tr_rng_next_range(&sim->main_rand, 2, 6, 56529u);
            int32_t pk = (int32_t)(proj - sim->projectiles);
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);

            for (k = 0; k < n; k++) {
                /* Projectile.cs 56531-56540: the +0.01 / -0.01 both land
                 * on X. */
                float x = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 56531u);
                float y, len;
                int32_t ps = -1;

                x += 0.01f;
                y = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 56533u);
                x -= 0.01f;
                len = (float)sqrt((double)(x * x + y * y));
                len = 8.0f / len;
                x *= len;
                y *= len;
                rc = tr_projectile_new(sim, cx - proj->old_velocity.x, cy - proj->old_velocity.y,
                                       x, y, 249, proj->damage, proj->knock_back, proj->owner,
                                       0.0f, 0.0f, 0.0f, &ps);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                    sim->projectiles[ps].crit += proj->crit;
                    sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                    sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                    sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                    sim->projectiles[ps].max_penetrate = 0;
                }
            }
        }
    } else if (proj->type == 249) {
        /* Stynger shrapnel. Projectile.cs 56544-56575. Sound skipped. */
        int32_t k, gs = 600, gt;
        float gx, gy;

        for (k = 0; k < 7; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.8f, 0.8f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.5f, 2.5f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56562u);
        rc = tr_npc_gore_new_slot(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt, 1.0f,
                                  &gs);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
        if (rc != TR_TICK_OK)
            return rc;
        gx *= 0.2f;
        gy *= 0.2f;
        gx += (float)tr_rng_next_range(&sim->main_rand, -1, 2, 56565u);
        gy += (float)tr_rng_next_range(&sim->main_rand, -1, 2, 56566u);
        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gx, gy);
        if (rc != TR_TICK_OK)
            return rc;
        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 100;
        proj->height = 100;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        proj->penetrate = -1;
        rc = tr_projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 370 || proj->type == 371 || proj->type == 936) {
        /* Love / Stink / Shimmer-colour potions. Projectile.cs 56997-57040
         * visuals, then the owner buff ring 57044-57063. Sound skipped. */
        int32_t k;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        if (proj->type != 936) {
            for (k = 0; k < 5; k++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 13, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < 30; k++) {
                float vx = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 57004u);
                float vy = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 57004u);
                float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                float m, gvx, gvy, sc;
                int32_t gt, gs = 600;
                tr_tick_gore_t *g;

                vx *= inv;
                vy *= inv;
                if (proj->type == 371) {
                    vx *= 0.4f;
                    vy *= 0.4f;
                }
                m = (float)tr_rng_next_range(&sim->main_rand, 4, 9, 57006u);
                gvx = vx * m * 0.66f + 0.0f;
                gvy = vy * m * 0.66f + 1.5f;
                gt = proj->type == 370 ? 331
                                       : tr_rng_next_range(&sim->main_rand, 435, 438, 57020u);
                sc = proj->type == 370
                    ? (float)tr_rng_next_range(&sim->main_rand, 40, 141, 57006u) * 0.01f
                    : (float)tr_rng_next_range(&sim->main_rand, 20, 100, 57020u) * 0.01f;
                rc = gore_new(sim, cx + vx * 10.0f, cy + vy * 10.0f, gvx, gvy, gt, sc, &gs);
                if (rc != TR_TICK_OK)
                    return rc;
                g = gore_slot_obj(sim, gs);
                if (g)
                    g->sticky = 0;
            }
        } else {
            for (k = 0; k < 20; k++) {
                int32_t ds = 6000;
                uint8_t cr, cg, cb;

                tr_projectile_hsl_to_rgb(0.7f + 0.2f * rng_next_float(sim, 57027u), 1.0f, 0.7f,
                                         &cr, &cg, &cb);
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 4, 0.0f, 0.0f, 150, cr, cg, cb, 127, 1.0f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
                tr_projectile_hsl_to_rgb(0.7f + 0.2f * rng_next_float(sim, 57032u), 1.0f, 0.5f,
                                         &cr, &cg, &cb);
                ds = 6000;
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 4, 0.0f, 0.0f, 150, cr, cg, cb, 127, 1.8f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->owner == sim->world.my_player) {
            int32_t bt = proj->type == 371 ? 120 : proj->type == 936 ? 320 : 119;
            int32_t n = sim->npc_count < 200 ? sim->npc_count : 200;

            for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
                tr_tick_player_t *pp = &sim->players[k];
                float px = pp->position.x + (float)(pp->width / 2) - cx;
                float py = pp->position.y + (float)(pp->height / 2) - cy;

                if (pp->active && !pp->dead && (float)sqrt((double)(px * px + py * py)) < 80.0f) {
                    rc = tr_player_add_buff(sim, pp, bt, 1800, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            for (k = 0; k < n; k++) {
                tr_tick_npc_t *o = &sim->npcs[k];
                float ox = o->position.x + (float)(o->width / 2) - cx;
                float oy = o->position.y + (float)(o->height / 2) - cy;

                if (o->active && o->life > 0 && (float)sqrt((double)(ox * ox + oy * oy)) < 80.0f) {
                    rc = tr_npc_add_buff(sim, o, bt, 1800, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    } else if (proj->type == 659) {
        /* Spirit Flame. Projectile.cs 52220-52256. Sound skipped. */
        if (proj->ai[0] >= 0.0f) {
            int32_t k;
            float cx, cy;

            proj->position.x += (float)(proj->width / 2);
            proj->position.y += (float)(proj->height / 2);
            proj->width = 80;
            proj->height = 80;
            proj->position.x -= (float)(proj->width / 2);
            proj->position.y -= (float)(proj->height / 2);
            rc = tr_projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            cx = proj->position.x + (float)(proj->width / 2);
            cy = proj->position.y + (float)(proj->height / 2);
            for (k = 0; k < 30; k++) {
                int32_t ds = 6000;
                float sc = 2.0f + rng_next_float(sim, 52230u) * 0.5f;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 27, 0.0f, 0.0f, 0, 0, 0, 0, 0, sc, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
                if (k < 15) {
                    float a = (float)(k + 1) / 15.0f * 6.28318548f;
                    float fi = 1.5f + rng_next_float(sim, 52234u) * 0.5f;
                    tr_tick_vec2_t r = tr_rotated_by(0.0f, 1.0f, (double)a);
                    float m;

                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fi);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                    m = 5.0f + rng_next_float(sim, 52236u) * 1.5f;
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", r.x * m, r.y * m);
                } else {
                    tr_tick_vec2_t r = tr_rotated_by_random(sim, 0.0f, 1.0f,
                                                            3.1415927410125732, 52239u);
                    float nf = rng_next_float(sim, 52239u);
                    float third = 1.0f / 3.0f;
                    float fi;

                    rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                              cx + r.x * nf * (float)proj->width * third,
                                              cy + r.y * nf * (float)proj->width * third);
                    fi = 0.5f + rng_next_float(sim, 52240u) * 0.5f;
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fi);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < 10; k++) {
                int32_t ds = 6000;
                tr_tick_vec2_t r;
                float third = 1.0f / 3.0f, fi;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 31, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.5f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                r = tr_rotated_by_random(sim, 1.0f, 0.0f, 3.1415927410125732, 52249u);
                r = tr_rotated_by(r.x, r.y,
                                  (double)(float)atan2((double)proj->velocity.y,
                                                       (double)proj->velocity.x));
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          cx + r.x * (float)proj->width * third,
                                          cy + r.y * (float)proj->width * third);
                fi = 0.5f + rng_next_float(sim, 52250u) * 0.5f;
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fi);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (proj->type == 596) {
        /* Desert Spirit curse orb. Projectile.cs 52187-52218. Sound skipped. */
        int32_t k;
        float cx, cy, half;

        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 60;
        proj->height = 60;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        proj->damage = tr_npc_expert_mode(sim) ? 22 : 30;
        rc = tr_projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        half = 1.0f / 2.0f;
        for (k = 0; k < 24; k++) { /* 4 smoke (31), then 20 fire (27) */
            int32_t ds = 6000;
            int first = k < 4;
            tr_tick_vec2_t r;
            float nd;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, first ? 31 : 27, 0.0f, 0.0f, first ? 100 : 0,
                                 0, 0, 0, 0, first ? 1.5f : 2.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            r = tr_rotated_by_random(sim, 0.0f, 1.0f, 3.1415927410125732,
                                     first ? 52200u : 52205u);
            nd = (float)tr_rng_next_double(&sim->main_rand, first ? 52200u : 52205u);
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      cx + r.x * nd * (float)proj->width * half,
                                      cy + r.y * nd * (float)proj->width * half);
            if (!first) {
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;
            tr_tick_vec2_t r;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            r = tr_rotated_by_random(sim, 1.0f, 0.0f, 3.1415927410125732, 52213u);
            r = tr_rotated_by(r.x, r.y,
                              (double)(float)atan2((double)proj->velocity.y,
                                                   (double)proj->velocity.x));
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      cx + r.x * (float)proj->width * half,
                                      cy + r.y * (float)proj->width * half);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 474) {
        /* Merchant Bone Arrow. Projectile.cs 54751-54756. Sound skipped. */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 26, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0.9f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 981) {
        /* Silver Bullet. Projectile.cs 55116-55122: HitTiles, then
         * ParticleOrchestrator.Spawn_SilverBulletSparkle (netMode 0, so
         * SpawnParticlesDirect runs; ParticleOrchestrator.cs 1036-1057):
         * five Main.rand.NextFloat draws, the particle is presentation. */
        int32_t k;

        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 5; k++)
            (void)rng_next_float(sim, 1038u);
    } else if (proj->type == 585) {
        /* Clothier's curse. Projectile.cs 52314-52329. Sound skipped. */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 26, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.3f),
                                              -(proj->old_velocity.y * 0.3f));
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                                 proj->width - 8, proj->height - 8, 27, 0.0f, 0.0f, 100, 0, 0, 0,
                                 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 772) {
        /* Geode. Projectile.cs 54368-54395. Sound skipped; velocity *= 1.9
         * sits inside the first loop as written. */
        static const int32_t k_gem_dust[5] = { 86, 87, 88, 89, 90 };
        int32_t k;

        for (k = 0; k < 6; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 1, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            proj->velocity.x *= 1.9f;
            proj->velocity.y *= 1.9f;
        }
        for (k = 0; k < 27; k++) {
            int32_t dt = k_gem_dust[tr_rng_next_max(&sim->main_rand, 5, 54375u)];
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0.7f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK) {
                vx *= 2.9f;
                vy *= 2.9f;
                vy *= 0.8f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.1f);
            if (rc == TR_TICK_OK && k >= 20)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player) {
            /* Projectile.DropGeodeLoot (Projectile.TML.cs 183-200) over
             * ItemID.Sets.GeodeDrops in insertion order (ItemID.TML.cs
             * 179-187): two distinct gems, stacks Next(3, 7). */
            int32_t list[7] = { 177, 178, 179, 180, 181, 182, 999 };
            int32_t n = 7, att;

            for (att = 0; att < 2 && n > 0; att++) {
                int32_t pick = tr_rng_next_max(&sim->main_rand, n, 57188u);
                int32_t item = list[pick];
                int32_t stack, j;

                for (j = pick; j + 1 < n; j++)
                    list[j] = list[j + 1];
                n--;
                stack = tr_rng_next_range(&sim->main_rand, 3, 7, 57189u);
                rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                                   tr_f32_to_i32(proj->position.y), proj->width, proj->height,
                                   item, stack, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (proj->type == 763) {
        /* Rolling cactus spike. Projectile.cs 54397-54406: velocity *= 1.9
         * inside the loop, as written. */
        int32_t k;

        for (k = 0; k < 4; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 40, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 54400u) == 0) {
                rc = tr_npc_dust_scale_mul(sim, ds, 0.8f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
            proj->velocity.x *= 1.9f;
            proj->velocity.y *= 1.9f;
        }
    } else if (proj->type >= 158 && proj->type <= 161) {
        /* Coin Gun coins. Projectile.cs 54266-54301. Sound skipped. */
        static const int32_t k_coin_dust[4] = { 9, 11, 19, 11 };
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, k_coin_dust[proj->type - 158], 0.0f, 0.0f, 0, 0,
                                 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->velocity.x * 0.5f),
                                              -(proj->velocity.y * 0.5f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 270 || proj->type == 837) {
        /* Skeletron skull 270 and Book of Skulls skull 837. Projectile.cs
         * 53910-53942. Sound skipped. */
        int32_t k;
        int sk = proj->type == 270;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 26, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.3f),
                                              -(proj->old_velocity.y * 0.3f));
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                                 proj->width - 8, proj->height - 8, sk ? 5 : 6, 0.0f, 0.0f, 100,
                                 0, 0, 0, 0, sk ? 1.5f : 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 286) {
        /* Exploding Bullet. Projectile.cs 55079-55110. Sound skipped. */
        int32_t k, gs = 600;
        float gvx = 0.0f, gvy = 0.0f;

        for (k = 0; k < 7; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 3; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 55091u);

            rc = tr_npc_gore_new_slot(sim, proj->position.x - 10.0f, proj->position.y - 10.0f,
                                      0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
            if (rc != TR_TICK_OK)
                return rc;
            gvx *= 0.3f;
            gvy *= 0.3f;
            gvx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 55094u) * 0.05f;
            gvy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 55095u) * 0.05f;
            rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player) {
            proj->local_ai[1] = -1.0f;
            proj->max_penetrate = 0;
            tr_projectile_resize(proj, 80, 80);
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 225) {
        /* Chlorophyte Arrow. Projectile.cs 54054-54059. Sound skipped. */
        int32_t k;

        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 40, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 89) {
        /* Crystal Bullet. Projectile.cs 54551-54569. Sound skipped. The two
         * draws of each shard offset are sequenced left to right. */
        int32_t k;

        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 68, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, 0.9f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player) {
            for (k = 0; k < 2; k++) {
                int32_t r1 = tr_rng_next_range(&sim->main_rand, 40, 70, 54564u);
                int32_t r2 = tr_rng_next_range(&sim->main_rand, -20, 21, 54564u);
                float num599 = (0.0f - proj->velocity.x) * (float)r1 * 0.01f + (float)r2 * 0.4f;
                int32_t r3 = tr_rng_next_range(&sim->main_rand, 40, 70, 54565u);
                int32_t r4 = tr_rng_next_range(&sim->main_rand, -20, 21, 54565u);
                float num600 = (0.0f - proj->velocity.y) * (float)r3 * 0.01f + (float)r4 * 0.4f;
                int32_t ps = 1000;
                size_t pk = (size_t)(proj - sim->projectiles);

                rc = tr_projectile_new(sim, proj->position.x + num599, proj->position.y + num600,
                                       num599, num600, 90,
                                       (int32_t)((double)proj->damage * 0.5), 0.0f, proj->owner,
                                       0.0f, 0.0f, 0.0f, &ps);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                    /* GetProjectileSource_FromThis (Projectile.TML.cs 143-159). */
                    sim->projectiles[ps].crit += proj->crit;
                    sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                    sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                    sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                }
            }
        }
    } else if (proj->type == 91 || proj->type == 92) {
        /* Holy Arrow and its star. Projectile.cs 54516-54549. Sound skipped. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 150, 0, 0, 0, 0, 1.2f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 3; k++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 16, 18, 54523u);

            rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                 proj->velocity.x * 0.05f, proj->velocity.y * 0.05f, gt, 1.0f,
                                 NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if ((proj->type == 91 || (proj->type == 92 && proj->ai[0] > 0.0f))
            && proj->owner == sim->world.my_player) {
            float x = proj->position.x
                + (float)tr_rng_next_range(&sim->main_rand, -400, 400, 54527u);
            float y = proj->position.y
                - (float)tr_rng_next_range(&sim->main_rand, 600, 900, 54528u);
            float num590 = proj->position.x + (float)(proj->width / 2) - x;
            float num591 = proj->position.y + (float)(proj->height / 2) - y;
            float num593 = (float)sqrt((double)(num590 * num590 + num591 * num591));
            int32_t num594 = proj->damage;
            int32_t ps = 1000;
            size_t pk = (size_t)(proj - sim->projectiles);

            num593 = 22.0f / num593;
            num590 *= num593;
            num591 *= num593;
            if (proj->type == 91)
                num594 /= 3;
            rc = tr_projectile_new(sim, x, y, num590, num591, 92, num594, proj->knock_back,
                                   proj->owner, 0.0f, 0.0f, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                /* GetProjectileSource_FromThis (Projectile.TML.cs 143-159). */
                sim->projectiles[ps].crit += proj->crit;
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                sim->projectiles[ps].ai[1] = proj->position.y;
                if (proj->type == 91)
                    sim->projectiles[ps].ai[0] = 1.0f;
            }
        }
    } else if (proj->type == 178) {
        /* Confetti Gun burst. Projectile.cs 54094-54120. */
        rc = confetti_kill(sim, proj, 85, proj->velocity.x, proj->velocity.y, 40,
                           proj->velocity.x, proj->velocity.y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 289) {
        /* Confetti (Flask of Party imbue). Projectile.cs 54121-54147. */
        rc = confetti_kill(sim, proj, 30, proj->velocity.x, proj->velocity.y, 15,
                           proj->velocity.x, proj->velocity.y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 284) {
        /* Party Bullet. Projectile.cs 55052-55076 (no sound). Dust takes
         * (0f - velocity) * 0.3f, gore -velocity * 0.3f (signed zero). */
        rc = confetti_kill(sim, proj, 10, (0.0f - proj->velocity.x) * 0.3f,
                           (0.0f - proj->velocity.y) * 0.3f, 5, -proj->velocity.x * 0.3f,
                           -proj->velocity.y * 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 282 || proj->type == 283) {
        /* Venom Arrow / Bullet. Projectile.cs 55041-55050. Sound skipped. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 171, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(
                    sim, ds, "scale",
                    (float)tr_rng_next_range(&sim->main_rand, 1, 10, 55045u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.75f, 0.75f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 103 || proj->type == 278) {
        /* Cursed / Ichor Arrow. Projectile.cs 54763-54786. Sound skipped. */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, proj->type == 103 ? 75 : 169, 0.0f, 0.0f, 100, 0,
                                 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, proj->type == 103 ? 54767u : 54779u) == 0) {
                rc = tr_npc_dust_scale_mul(sim, ds, proj->type == 103 ? 2.5f : 1.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (proj->type == 120) {
        /* Frost Arrow. Projectile.cs 54076-54085. Sound skipped. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x - proj->velocity.x,
                                 proj->position.y - proj->velocity.y, proj->width, proj->height,
                                 67, proj->velocity.x, proj->velocity.y, 100, 0, 0, 0, 0, 1.0f,
                                 &ds);
            if (rc == TR_TICK_OK && k < 5)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 495) {
        /* Shadowflame Arrow. Projectile.cs 53291-53298. */
        int32_t k;

        for (k = 0; k < 15; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                                 proj->position.y + (float)(proj->height / 2), 10, 10, 27, 0.0f,
                                 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.3f),
                                              -(proj->old_velocity.y * 0.3f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 723) {
        /* Projectile.cs 54472-54492: star cloak star (Sound is presentation). */
        int32_t k;
        for (k = 0; k < 10; k++) {
            int32_t dslot = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 88, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 150, 0, 0, 0, 0, 1.2f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_bool(sim, dslot, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, dslot, 2.0f, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 3; k++) {
            /* SelectRandom(16, 17, 17), then gore.velocity *= 2f. */
            static const int32_t k_gore[3] = { 16, 17, 17 };
            int32_t gt = k_gore[tr_rng_next_max(&sim->main_rand, 3, 54484u)];
            float gx = (proj->velocity.x * 0.05f) * 2.0f;
            float gy = (proj->velocity.y * 0.05f) * 2.0f;
            rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y, gx, gy, gt,
                                 1.0f, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player
            && sim->players[proj->owner].star_cloak_cooldown == 0) {
            sim->players[proj->owner].star_cloak_cooldown = 60;
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y), proj->width, proj->height,
                               4143, 1, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type >= 724 && proj->type <= 726) {
        /* Projectile.cs 54493-54516: star cloak stars (Sound is presentation). */
        int32_t k;
        for (k = 0; k < 10; k++) {
            int32_t dslot = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 150, 0, 0, 0, 0, 1.2f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 3; k++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 16, 18, 54508u);
            rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                 proj->velocity.x * 0.05f, proj->velocity.y * 0.05f, gt, 1.0f,
                                 NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 9 || proj->type == 12 || proj->type == 503
               || proj->type == 955) {
        rc = kill_star_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style8_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_008_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style9_supported_type(proj->type)) {
        /* Projectile.cs 50966-51203. Resize, Damage, Resize, then dust. */
        {
            int32_t ow = proj->width;
            int32_t oh = proj->height;
            int32_t nw = (proj->type == 34) ? 96 : 128;
            tr_projectile_resize(proj, nw, nw);
            proj->max_penetrate = -1;
            proj->penetrate = -1;
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            tr_projectile_resize(proj, ow, oh);
        }
        rc = tr_projectile_ai_style_009_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style11_supported_type(proj->type)) {
        /* No Kill visuals. Projectile.cs 50708. */
    } else if (proj->type == 606) {
        /* Scutlix laser. Projectile.cs 53271-53279. */
        int32_t num381 = tr_rng_next_range(&sim->main_rand, 3, 7, 53272u), k;

        for (k = 0; k < num381; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim,
                                 proj->position.x + (float)(proj->width / 2) - proj->velocity.x * 0.5f,
                                 proj->position.y + (float)(proj->height / 2) - proj->velocity.y * 0.5f,
                                 0, 0, 182, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.6f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 658) {
        /* Sand Elemental sandnado marker. Projectile.cs 52089-52110 (critters lane). */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 269, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 0, 0, 0, 0, 0, 0.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 3, 52092u) == 0) {
                float fi = 0.75f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52093u) * 0.01f;
                float sc = 0.25f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52094u) * 0.005f;
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fi);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_i32(sim, ds, "type", tr_npc_dust_get_type(sim, ds) + 1);
            } else {
                float sc = 1.0f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52100u) * 0.01f;
                rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK) {
                vx *= 1.25f;
                vy *= 1.25f;
                vx -= proj->old_velocity.x * (1.0f / 10.0f);
                vy -= proj->old_velocity.y * (1.0f / 10.0f);
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 440) {
        /* Laser Machinegun laser. Projectile.cs 53261-53269. */
        int32_t num378 = tr_rng_next_range(&sim->main_rand, 3, 7, 53262u), k;

        for (k = 0; k < num378; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim,
                                 proj->position.x + (float)(proj->width / 2) - proj->velocity.x * 0.5f,
                                 proj->position.y + (float)(proj->height / 2) - proj->velocity.y * 0.5f,
                                 0, 0, 135, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 449) {
        /* Saucer turret laser. Projectile.cs 53281-53289. */
        int32_t num384 = tr_rng_next_range(&sim->main_rand, 3, 7, 53282u), k;

        for (k = 0; k < num384; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim,
                                 proj->position.x + (float)(proj->width / 2) - proj->velocity.x * 0.5f,
                                 proj->position.y + (float)(proj->height / 2) - proj->velocity.y * 0.5f,
                                 0, 0, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type >= 191 && proj->type <= 194) {
        /* Pygmy Kill gore. Projectile.cs 54302-54306. */
        int32_t gslot = 600;
        float gvx = 0.0f, gvy = 0.0f;
        int32_t gtype = tr_rng_next_range(&sim->main_rand, 61, 64, 54303u);

        rc = tr_npc_gore_new(sim, proj->position.x - (float)(proj->width / 2),
                             proj->position.y - (float)(proj->height / 2), 0.0f, 0.0f, gtype,
                             proj->scale, &gslot);
        if (rc != TR_TICK_OK)
            return rc;
        if (gslot >= 0 && gslot <= 600) {
            rc = tr_npc_gore_get_vec2(sim, gslot, "velocity", &gvx, &gvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gslot, "velocity", gvx * 0.1f, gvy * 0.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 491 || proj->type == 254) {
        /* Flying Knife and Magnet Sphere: no Kill arm (Projectile.cs 50708-57060). */
    } else if (tr_projectile_style105_supported_type(proj->type)) {
        /* SporeTrap 567 / SporeTrap2 568: no Kill visual arm.
         * Projectile.cs 50708-57404. Sound skipped under dedServ. */
    } else if (tr_projectile_style101_supported_type(proj->type)
               || tr_projectile_style100_supported_type(proj->type)) {
        /* MinecartMechLaser 591, Medusa ray 536 and head 535: no Kill arm. */
    } else if (tr_projectile_style90_supported_type(proj->type)) {
        /* Magic Lantern 492: no Kill arm (Projectile.cs 50708-57060). */
    } else if (tr_projectile_style089_supported_type(proj->type)) {
        /* Portal 490: shared switch alpha drain (Projectile.cs 39522-39528).
         * The second switch clears flag3 (39828-39831), so no ai[0]
         * increment; no type-490 dust or gore arm. */
        proj->alpha -= 15;
        if (proj->alpha < 0)
            proj->alpha = 0;
    } else if (tr_projectile_style150_supported_type(proj->type)) {
        /* Golf club helper 722: no Kill arm (Projectile.cs 50708-55500 has no
         * type 722 case). */
    } else if (tr_projectile_style18_supported_type(proj->type)) {
        rc = kill_style18_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style19_supported_type(proj->type)) {
        /* Projectile.Kill has no spear visual arm for the census types.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style20_supported_type(proj->type)) {
        /* Projectile.cs 18939-19021 Kill from !channel has no type-local
         * dust or gore. Sound skipped under dedServ. */
    } else if (tr_projectile_style21_supported_type(proj->type)) {
        rc = tr_projectile_style21_kill_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 80) {
        /* Projectile.cs 54701-54716. Sound skipped under dedServ. */
        if (proj->ai[0] >= 0.0f) {
            int32_t k;

            for (k = 0; k < 10; k++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 67, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        {
            int32_t tx = tr_f32_to_i32(proj->position.x) / 16;
            int32_t ty = tr_f32_to_i32(proj->position.y) / 16;
            if (tile_in_world(&sim->ck->world, tx, ty)
                && tile_active_at(&sim->ck->world, tx, ty)
                && tile_type_at(&sim->ck->world, tx, ty) == 127) {
                rc = tr_tick_kill_tile(sim, tx, ty);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (tr_projectile_style25_supported_type(proj->type)) {
        rc = kill_style25_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style27_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_027_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style28_supported_type(proj->type)) {
        rc = kill_style28_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style29_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_029_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style6_supported_type(proj->type)) {
        /* No Kill visuals for powders. Projectile.cs 50708. */
    } else if (tr_projectile_style30_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_030_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style31_supported_type(proj->type)) {
        /* No Kill visuals for Clentaminator sprays. Projectile.cs 50708. */
    } else if (tr_projectile_style32_supported_type(proj->type)) {
        /* No Kill visuals. Drop is item 859 at Projectile.cs 57362. */
    } else if (tr_projectile_style34_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_034_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style35_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_035_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style36_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_036_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style40_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_040_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style39_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 190 has no Kill visual arm. */
    } else if (tr_projectile_style126_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-654 Kill arm. */
    } else if (tr_projectile_style114_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-602 Kill arm. */
    } else if (proj->type == 601) {
        rc = tr_projectile_kill_601(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style142_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-699 / 700 / 708 Kill arm. */
    } else if (tr_projectile_style140_supported_type(proj->type)
               || tr_projectile_style141_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-697 / 698 / 707 Kill arm. */
    } else if (tr_projectile_style123_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_123_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style41_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 221 has no Kill visual arm.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style42_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 226 has no Kill visual arm. Sound
         * skipped under Main.dedServ. */
    } else if (tr_projectile_style43_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_043_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style44_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_044_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style45_supported_type(proj->type)) {
        rc = tr_projectile_style45_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style46_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708. */
    } else if (tr_projectile_style50_supported_type(proj->type)) {
        rc = tr_projectile_style50_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style53_supported_type(proj->type)) {
        rc = tr_projectile_style53_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style54_supported_type(proj->type)) {
        /* Main.projPet[317]; Kill skips the visual arm. Projectile.cs 54307. */
    } else if (tr_projectile_style55_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_055_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 344) {
        /* North Pole snowflake. Projectile.cs 53751-53760. */
        int32_t k;

        for (k = 0; k < 8; k++) {
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 197, 0.0f, 0.0f, 50, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          vx * 0.75f - proj->velocity.x * 0.025f,
                                          vy * 0.75f - proj->velocity.y * 0.025f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (tr_projectile_style57_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_057_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style59_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708. */
    } else if (tr_projectile_style63_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_063_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style72_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_072_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style77_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under dedServ. */
    } else if (tr_projectile_style78_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_078_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style80_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_080_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style84_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under dedServ. */
    } else if (tr_projectile_style86_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under dedServ. */
    } else if (tr_projectile_style089_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 490 has no Kill visual body.
         * Sound is presentation. */
    } else if (tr_projectile_style87_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708-57042. */
    } else if (tr_projectile_style100_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 535 has no Kill visual arm.
         * Sound skipped under Main.dedServ. */
    } else if (tr_projectile_style113_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_113_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style111_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708. */
    } else if (tr_projectile_style121_supported_type(proj->type)) {
        /* Stardust Dragon segments: six dust 135. Projectile.cs 52257-52263. */
        int32_t k;

        for (k = 0; k < 6; k++) {
            int32_t d = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 135, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &d);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_npc_dust_set_bool(sim, d, "noGravity", 1) != 0
                || tr_npc_dust_set_bool(sim, d, "noLight", 1) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust noGravity Projectile.cs 52260");
        }
    } else if (tr_projectile_style124_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-124 Kill visual body. */
    } else if (tr_projectile_style10_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_010_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style130_supported_type(proj->type)) {
        /* Projectile.cs 50708. Flameburst towers have no Kill dust arm.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style139_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-139 Kill visual body.
         * Sound skipped under dedServ. */
    } else if (tr_projectile_style24_supported_type(proj->type)) {
        /* No type-90/94 Kill visual body. Sound skipped under dedServ. */
    } else if (tr_projectile_style49_supported_type(proj->type)) {
        rc = kill_style49_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style51_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-293/297 Kill visual body.
         * Sound skipped under dedServ. */
    } else if (tr_projectile_style52_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-52 Kill visual body. */
    } else if (tr_projectile_style58_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 351 Present has no Kill visual
         * arm. SoundEngine is skipped under Main.dedServ. */
    } else if (proj->type == 868 || proj->type == 869 || proj->type == 996) {
        /* Tree / background / moon globes. Projectile.cs 53415-53436. Sound skipped. */
        int32_t k;

        for (k = 0; k < 15; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 13, 0.0f, -2.0f, 0, 0, 0, 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.net_mode != 1) {
            if (proj->type == 996) {
                /* WorldGen.RandomizeMoonState(Main.rand, garenteeNewStyle: true).
                 * WorldGen.cs 3690-3696. */
                int32_t old = sim->world.moon_type;

                do {
                    sim->world.moon_type = tr_rng_next_max(&sim->main_rand, 9, 3693u);
                } while (old == sim->world.moon_type);
            } else if (proj->type == 868) {
                /* WorldGen.TreeTops.RandomizeTreeStyleBasedOnWorldPosition.
                 * Projectile.cs 53423-53425, TreeTopsInfo.cs 69-155. */
                rc = kill_868_randomize_tree_tops(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                /* WorldGen.RandomizeBackgroundBasedOnPlayer.
                 * Projectile.cs 53426-53428, WorldGen.cs 3706-3821. */
                rc = kill_869_randomize_bg(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (proj->type == 510) {
        /* Toxic Flask. Projectile.cs 53400-53413. Sound skipped. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t n, k, pk = (int32_t)(proj - sim->projectiles);

        rc = tr_npc_gore_new(sim, cx, cy, -proj->old_velocity.x * 0.2f,
                             -proj->old_velocity.y * 0.2f, 704, 1.0f, NULL);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_new(sim, cx, cy, -proj->old_velocity.x * 0.2f,
                                 -proj->old_velocity.y * 0.2f, 705, 1.0f, NULL);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->owner == sim->world.my_player) {
            n = tr_rng_next_range(&sim->main_rand, 20, 31, 53405u);
            for (k = 0; k < n; k++) {
                float vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 53407u);
                float vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 53407u);
                float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy)), m;
                int32_t ps = -1, t;

                vx *= inv;
                vy *= inv;
                m = (float)tr_rng_next_range(&sim->main_rand, 10, 201, 53409u) * 0.01f;
                vx *= m;
                vy *= m;
                t = 511 + tr_rng_next_max(&sim->main_rand, 3, 53410u);
                rc = tr_projectile_new(sim, cx, cy, vx, vy, t, proj->damage, 1.0f, proj->owner,
                                       0.0f, 0.0f, 0.0f, &ps);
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
    } else if (proj->type == 1012) {
        /* Projectile.cs 51237-51270. Sound skipped under dedServ. */
        static const uint8_t k_col[4][3] = {
            { 176, 64, 36 }, { 226, 116, 56 }, { 243, 175, 93 }, { 254, 210, 146 }
        };
        int32_t k;

        for (k = 0; k < 40; k++) {
            double a = (double)((float)k * (3.14159274f * 2.0f));
            float c = (float)cos(a), sn = (float)sin(a);
            float m = 2.0f + (float)tr_rng_next_double(&sim->main_rand, 51240u) * 0.5f;
            float v14x = (0.0f * c - 1.0f * sn) * m, v14y = (0.0f * sn + 1.0f * c) * m, f;
            int32_t ds = 6000;
            float ang, mag, ox, oy, px = 0.0f, py = 0.0f, vx = 0.0f, vy = 0.0f;

            f = (float)tr_rng_next_double(&sim->main_rand, 51241u);
            v14x += proj->velocity.x * f;
            v14y += proj->velocity.y * f;
            if (tr_rng_next_max(&sim->main_rand, 3, 51243u) == 0) {
                int32_t pick = tr_rng_next_max(&sim->main_rand, 3, 51244u);
                const uint8_t *col = k_col[pick == 0 ? 1 : pick == 1 ? 2 : 3];
                float sc;

                ang = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 51258u);
                mag = (float)tr_rng_next_double(&sim->main_rand, 51258u);
                ox = (float)cos((double)ang) * 18.0f * mag * proj->scale;
                oy = (float)sin((double)ang) * 18.0f * mag * proj->scale;
                sc = (float)tr_rng_next_double(&sim->main_rand, 51258u) * 1.0f + 1.0f;
                rc = tr_npc_dust_new(sim, proj->position.x + ox, proj->position.y + oy, 2, 2, 284,
                                     v14x, v14y, 0, col[0], col[1], col[2], 255, sc, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc == TR_TICK_OK && (isnan(vx) || isnan(vy)))
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px - proj->velocity.x,
                                              py - proj->velocity.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            } else {
                float sc;

                v14x *= 0.3f;
                v14y *= 0.3f;
                ang = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 51266u);
                mag = (float)tr_rng_next_double(&sim->main_rand, 51266u);
                ox = (float)cos((double)ang) * 18.0f * mag * proj->scale;
                oy = (float)sin((double)ang) * 18.0f * mag * proj->scale;
                sc = (float)tr_rng_next_double(&sim->main_rand, 51266u) * 0.3f + 0.6f;
                rc = tr_npc_dust_new(sim, proj->position.x + ox, proj->position.y + oy, 2, 2, 138,
                                     v14x, v14y, 0, 0, 0, 0, 0, sc, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc == TR_TICK_OK && (isnan(vx) || isnan(vy)))
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px - proj->velocity.x,
                                              py - proj->velocity.y);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 712) {
        /* Projectile.cs 55168-55193. Sound skipped under dedServ. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t n, k;

        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        n = tr_rng_next_range(&sim->main_rand, 6, 12, 55171u);
        for (k = 0; k < n; k++) {
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f, f, px = 0.0f, py = 0.0f;

            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 15, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            vx *= 1.6f;
            vy *= 1.6f;
            vy -= 1.0f;
            f = (float)tr_rng_next_double(&sim->main_rand, 55178u) * 2.0f - 1.0f;
            vx += -proj->velocity.x * f * 0.5f;
            vy += -proj->velocity.y * f * 0.5f;
            vx *= 0.7f;
            vy *= 0.7f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK) /* Color(255, 255, 255, 0) * 0.3f. */
                rc = tr_npc_dust_set_color(sim, ds, "color", 76, 76, 76, 0);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px + vx * 5.0f, py + vy * 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 3; k++) {
            int32_t gs = 600;
            float sc = 1.0f + ((float)tr_rng_next_double(&sim->main_rand, 55190u) * 2.0f - 1.0f)
                * 0.2f;
            float gx = 0.0f, gy = 0.0f;

            rc = tr_npc_gore_new_slot(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, 1008,
                                      sc, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gx * 4.0f, gy * 4.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 604) {
        /* Projectile.cs 50708-57404: no type-604 Kill visual arm. */
    } else if (tr_projectile_style60_supported_type(proj->type)) {
        rc = tr_projectile_style60_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 384 || proj->type == 386) {
        /* Sharknado / Cthulhunado. Projectile.cs 53598-53606: Color.Lerp(
         * CornflowerBlue, White, 0.3f) = (146, 180, 242, 255). */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 212, (float)(proj->direction * 2), 0.0f, 100, 0,
                                 0, 0, 0, 1.4f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, ds, "color", 146, 180, 242, 255);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (tr_projectile_style65_supported_type(proj->type)) {
        rc = tr_projectile_style65_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style68_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_068_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style70_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_070_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style75_supported_type(proj->type)) {
        /* Projectile.cs 50708. No type-specific Kill visuals for 460/615. */
    } else if (tr_projectile_style76_supported_type(proj->type)) {
        /* Projectile.cs 53100-53104. No type-local dust. Sound skipped. */
        rc = tr_projectile_style76_kill_mount(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style91_supported_type(proj->type)) {
        /* No type-496 Kill visual body. Sound skipped under dedServ. */
    } else if (tr_projectile_style93_supported_type(proj->type)) {
        /* Projectile.cs 55396-55429. Culled dust then explosion Damage. */
        rc = tr_projectile_ai_style_093_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->owner == sim->world.my_player) {
            proj->penetrate = -1;
            tr_projectile_resize(proj, 112, 112);
            proj->ai[0] = 2.0f;
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (tr_projectile_style95_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_095_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style131_supported_type(proj->type) || proj->type == 706) {
        /* Projectile.cs 51541-51623. Resize, Damage, then dust/gore. */
        int32_t num102 = 6;
        int32_t owner = proj->owner;
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && sim->players[owner].set_apprentice_t3)
            num102 += 7;
        tr_projectile_resize(proj, 16 * num102, 16 * num102);
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_projectile_ai_style_131_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style134_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-134 Kill visual body. */
    } else if (tr_projectile_style098_supported_type(proj->type)
               || tr_projectile_style107_supported_type(proj->type)
               || tr_projectile_style103_supported_type(proj->type)
               || tr_projectile_style085_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-526/540/575 Kill visual body. */
    } else if (tr_projectile_style122_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_122_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style083_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_083_kill(sim, proj);
        if (rc == TR_TICK_OK)
            rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style118_supported_type(proj->type)) {
        /* Nebula Arcanum 617 / 618. Projectile.cs 51995-52086, 52110-52132. */
        rc = tr_projectile_ai_style_118_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style081_supported_type(proj->type)
               || tr_projectile_style097_supported_type(proj->type)) {
        /* Influx Waver 451, Money Trough 525: no Kill visual arm
         * (Projectile.cs 50708-57042). */
    } else if (tr_projectile_style082_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_082_kill(sim, proj);
        if (rc == TR_TICK_OK)
            rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style135_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-922 Kill visual body. */
    } else if (tr_projectile_style194_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-1001 Kill visual body. */
    } else if (tr_projectile_style56_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-329 Kill visual body. */
    } else if (tr_projectile_style136_supported_type(proj->type)) {
        /* Projectile.cs 51350-51352 is a sound; no 687 Kill visual body. */
    } else if (tr_projectile_style161_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-161 Kill visual body. */
    } else if (tr_projectile_style165_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-165 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style170_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-870 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style0_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-0/457/458/832/874/924/925
         * Kill visual body. SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style066_supported_type(proj->type)
               || tr_projectile_style106_supported_type(proj->type)
               || tr_projectile_style108_supported_type(proj->type)
               || tr_projectile_style088_supported_type(proj->type)
               || tr_projectile_style105_supported_type(proj->type)) {
        /* Projectile.cs 50708. No type-local Kill visual body for styles
         * 66/88/106/108. SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style102_supported_type(proj->type)) {
        if (proj->type == 539) {
            int n;
            tr_tick_vec2_t unit_y;
            tr_tick_vec2_t center;
            /* Projectile.cs 52279-52312. Resize, Damage, then real dust
             * (critters lane). FNA Vector2 / float multiplies by 1 / divider. */
            tr_projectile_resize(proj, 80, 80);
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            unit_y.x = 0.0f;
            unit_y.y = 1.0f;
            for (n = 0; n < 54; n++) {
                static const int32_t dt[4] = { 31, 176, 180, 31 };
                static const int32_t da[4] = { 100, 200, 0, 0 };
                static const float dsc[4] = { 1.5f, 3.7f, 2.7f, 1.5f };
                int g = n < 4 ? 0 : (n < 24 ? 1 : (n < 44 ? 2 : 3));
                int32_t ds = 6000;
                tr_tick_vec2_t spin;
                float m;
                center = entity_center(proj->position, proj->width, proj->height);
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, dt[g], 0.0f, 0.0f, da[g], 0, 0, 0, 0, dsc[g],
                                     &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                if (g < 2) {
                    spin = vec_rotated_by_random(sim, unit_y, 3.1415927410125732, 52288u);
                    m = (float)tr_rng_next_double(&sim->main_rand, 52288u);
                    spin.x = spin.x * m * (float)proj->width * (1.0f / 2.0f);
                    spin.y = spin.y * m * (float)proj->width * (1.0f / 2.0f);
                } else {
                    spin = vec_rotated_by_random(sim, (tr_tick_vec2_t){ 1.0f, 0.0f },
                                                 3.1415927410125732, 52300u);
                    spin = vec_rotated_by(spin, (double)vec_to_rotation(proj->velocity));
                    spin.x = spin.x * (float)proj->width * (1.0f / 2.0f);
                    spin.y = spin.y * (float)proj->width * (1.0f / 2.0f);
                }
                rc = tr_npc_dust_set_vec2(sim, ds, "position", center.x + spin.x,
                                          center.y + spin.y);
                if (rc == TR_TICK_OK && g > 0)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK && g > 0)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        /* Types 573/574 have no type-local Kill visual body. */
    } else if (tr_projectile_style112_supported_type(proj->type)) {
        if (proj->type == 644) {
            rc = tr_projectile_ai_style_112_kill644(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 590) {
            int n;
            int32_t dust_type;
            int32_t gore_type;
            float gore_scale;
            int32_t slot;
            tr_tick_gore_t *obj;
            /* Projectile.cs 52330-52356. Sound skipped. Gore runs. */
            dust_type = 165;
            if (proj->ai[2] == 1.0f)
                dust_type = 31;
            for (n = 0; n < 10; n++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, dust_type, 0.0f, 0.0f, 50, 0, 0, 0, 0, 1.5f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            gore_scale = 0.6f + rng_next_float(sim, 52343u) * 0.4f;
            gore_type = 375;
            if (proj->ai[2] == 1.0f)
                gore_type = 61;
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f,
                          gore_type, gore_scale, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            obj = gore_slot_obj(sim, slot);
            gore_mul_vel(obj, 0.3f);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f,
                          gore_type + 1, gore_scale, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            obj = gore_slot_obj(sim, slot);
            gore_mul_vel(obj, 0.3f);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f,
                          gore_type + 2, gore_scale, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            obj = gore_slot_obj(sim, slot);
            gore_mul_vel(obj, 0.3f);
        }
        if (proj->type == 836) {
            int n;
            for (n = 0; n < 3; n++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 31, 0.0f, 0.0f, 50, 255, 255, 255, 255, 0.8f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (tr_projectile_style137_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under dedServ. */
    } else if (tr_projectile_style138_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under Main.dedServ. */
    } else if (tr_projectile_style157_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_157_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style163_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-820 Kill visual body. */

    } else if (tr_projectile_style147_supported_type(proj->type)) {
        /* Projectile.cs 53344-53354. PlaySound skipped under Main.dedServ.
         * Resize, Damage, then AI_147_Explosion. */
        {
            int32_t nw = 128;
            if (proj->type == 717 || proj->type == 718)
                nw = 240;
            tr_projectile_resize(proj, nw, nw);
        }
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_projectile_ai_style_147_explosion(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style148_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708. */

    } else if (tr_projectile_style159_supported_type(proj->type)) {
        /* Projectile.cs 55155-55166. PlaySound skipped under Main.dedServ. */
        if (proj->owner == sim->world.my_player && !proj->no_drop_item) {
            int32_t drop = (proj->type == 762) ? 4344 : 4343;
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, drop, 1, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }

    } else if (tr_projectile_style160_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Kites have no Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style153_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-733 Kill visual body. */

    } else if (tr_projectile_style189_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-978 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style194_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-1001 Kill visual body. */

    } else if (tr_projectile_style145_supported_type(proj->type)) {
        /* Projectile.cs 51356-51361. GetActiveSound skipped under dedServ. */

    } else if (tr_projectile_style151_supported_type(proj->type)) {
        /* Projectile.cs 54442-54461. Dust and screen-gore body. */
        rc = tr_projectile_ai_style_151_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 729 || proj->type == 976) {
        rc = tr_projectile_ai_style_152_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 977) {
        /* Projectile.cs 54463 arm is type-729 only; no 977 Kill visual. */

    } else if (tr_projectile_style154_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 734 has no Kill visual body. */

    } else if (tr_projectile_style167_supported_type(proj->type)) {
        /* Projectile.cs 51315-51345. Dust/particle then resize+Damage. */
        rc = tr_projectile_ai_style_167_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        tr_projectile_resize(proj, 128, 128);
        proj->max_penetrate = -1;
        proj->penetrate = -1;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style175_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 908 has no Kill visual arm. Sound
         * skipped under Main.dedServ. */

    } else if (tr_projectile_style178_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-918 Kill visual body.
         * First-tick dust/gore live in AI_178. Sound skipped under dedServ. */

    } else if (tr_projectile_style179_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 919 has no Kill visual arm.
         * Dust and sound stay skipped under Main.dedServ. */

    } else if (tr_projectile_style180_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-923 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style155_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-754 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style166_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-166 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style176_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-916 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style181_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_181_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style185_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 476 has no Kill visual arm.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style186_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-950 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style177_supported_type(proj->type)) {
        /* Type 917 has no Kill visual arm. Type 969 only stops a tracked
         * sound; SoundEngine is skipped under Main.dedServ.
         * Projectile.cs 54578-54584. */

    } else if (tr_projectile_style184_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_184_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style169_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-864 Kill visual body.
         * Sound skipped under Main.dedServ. */

    } else if (tr_projectile_style172_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 871 has no Kill visual body.
         * SoundEngine and Dust are skipped under Main.dedServ. */

    } else if (tr_projectile_style173_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-872 Kill visual body.
         * SoundEngine and Dust are skipped under Main.dedServ. */

    } else if (tr_projectile_style188_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 974 has no Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style192_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 995 has no Kill visual arm.
         * Sound skipped under Main.dedServ. */

    } else if (tr_projectile_style171_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_171_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style193_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 85 has no Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style195_supported_type(proj->type)) {
        rc = kill_style195_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style158_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 759 has no Kill visual body.
         * Dust and sound are skipped under Main.dedServ. */
    } else if (tr_projectile_style164_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-831/970 Kill visual body. */
    } else if (tr_projectile_style162_supported_type(proj->type)) {
        float f;
        tr_tick_vec2_t unit_y;
        /* Projectile.cs 51305-51312. Argument RNG always runs; NewDustPerfect
         * culls then dummy writes. */
        unit_y.x = 0.0f;
        unit_y.y = 1.0f;
        for (f = 0.0f; f < 1.0f; f += 0.34f) {
            tr_tick_vec2_t sq;
            tr_tick_vec2_t pos;
            tr_tick_vec2_t vel;
            float two_pi;
            sq = next_vector2_square(sim, 0.0f, 1.0f, 51307u);
            pos.x = proj->position.x + (float)proj->width * sq.x;
            pos.y = proj->position.y + (float)proj->height * sq.y;
            two_pi = (float)3.14159265358979323846 * 2.0f;
            vel = vec_rotated_by(unit_y,
                                 (double)(f * two_pi
                                          + rng_next_float(sim, 51307u)
                                                * two_pi * 0.5f));
            {
                float mag = 2.0f + rng_next_float(sim, 51307u) * 0.5f;
                vel.x *= mag;
                vel.y *= mag;
            }
            {
                /* NewDustPerfect(pos, 278, vel, 150, Color.Lerp(White, (255, 215, 0), NextFloat),
                 * 0.4f).noGravity = true. Projectile.cs 51305-51312. */
                float lt = rng_next_float(sim, 51307u);
                int32_t ds = 6000;
                uint8_t cr = (uint8_t)tr_f32_to_i32(255.0f + ((float)255 - 255.0f) * lt);
                uint8_t cg = (uint8_t)tr_f32_to_i32(255.0f + ((float)215 - 255.0f) * lt);
                uint8_t cb = (uint8_t)tr_f32_to_i32(255.0f + ((float)0 - 255.0f) * lt);

                rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, 278, 0.0f, 0.0f, 150, cr, cg, cb,
                                     255, 0.4f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", pos.x, pos.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (f = 0.0f; f < 1.0f; f += 0.34f) {
            tr_tick_vec2_t sq;
            tr_tick_vec2_t pos;
            tr_tick_vec2_t vel;
            float two_pi;
            sq = next_vector2_square(sim, 0.0f, 1.0f, 51311u);
            pos.x = proj->position.x + (float)proj->width * sq.x;
            pos.y = proj->position.y + (float)proj->height * sq.y;
            two_pi = (float)3.14159265358979323846 * 2.0f;
            vel = vec_rotated_by(unit_y,
                                 (double)(f * two_pi
                                          + rng_next_float(sim, 51311u)
                                                * two_pi * 0.5f));
            {
                float mag = 1.0f + rng_next_float(sim, 51311u) * 0.5f;
                vel.x *= mag;
                vel.y *= mag;
            }
            {
                /* NewDustPerfect(pos, 278, vel, 150, Color.Lerp(White, (255, 231, 69), NextFloat),
                 * 0.7f).noGravity = true. Projectile.cs 51305-51312. */
                float lt = rng_next_float(sim, 51311u);
                int32_t ds = 6000;
                uint8_t cr = (uint8_t)tr_f32_to_i32(255.0f + ((float)255 - 255.0f) * lt);
                uint8_t cg = (uint8_t)tr_f32_to_i32(255.0f + ((float)231 - 255.0f) * lt);
                uint8_t cb = (uint8_t)tr_f32_to_i32(255.0f + ((float)69 - 255.0f) * lt);

                rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, 278, 0.0f, 0.0f, 150, cr, cg, cb,
                                     255, 0.7f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", pos.x, pos.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        /* Projectile.cs 51347-51348: if (type == 818) Damage(). */
        if (proj->type == 818) {
            rc = tr_projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (tr_projectile_style168_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 857 has no Kill visual arm.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style183_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-183 Kill visual body.
         * GetAlpha is presentation. Sound skipped under Main.dedServ. */
    } else if (tr_projectile_style187_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-187 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style190_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-190 Kill visual body. */
    } else if (tr_projectile_style191_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_191_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style182_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 933 has no Kill visual body. */
    } else if (tr_projectile_style73_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Types 419-422 have no Kill visual arm. */
    } else if (tr_projectile_style92_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Types 511-513 and 1007 have no Kill
         * visual arm. Sound skipped under Main.dedServ. */
    } else if (tr_projectile_style117_supported_type(proj->type)) {
        /* Projectile.cs 51885-51936. Type 608 resizes via Damage then dust
         * and gore. Types 612, 624, 953 have no Kill visual arm. */
        if (proj->type == 608) {
            proj->max_penetrate = -1;
            proj->penetrate = -1;
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_projectile_ai_style_117_kill_visuals(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (tr_projectile_style144_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. DD2 pets have no Kill visual arm. */
    } else if (proj->bobber || proj->ai_style == 61) {
        /* Projectile.cs 51702. PlaySound/PopupText skipped under dedServ. */
        rc = tr_player_fishing_bobber_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 507 || proj->type == 508) {
        /* Projectile.cs 53608-53624. Twenty culled dusts; the shared dummy
         * slot takes the position/velocity writes. */
        float nx = proj->old_velocity.x;
        float ny = proj->old_velocity.y;
        float len = sqrtf(nx * nx + ny * ny);
        float px;
        float py;
        int k;

        if (len > 0.0f) {
            /* Vector2.Normalize multiplies by 1 / length. */
            float inv = 1.0f / len;

            nx *= inv;
            ny *= inv;
        }
        px = proj->position.x + nx * 16.0f;
        py = proj->position.y + ny * 16.0f;
        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, px, py, proj->width, proj->height, 81,
                                 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_mid_center(sim, ds,
                                            proj->position.x + (float)(proj->width / 2),
                                            proj->position.y + (float)(proj->height / 2));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->old_velocity.x * 0.4f,
                                              proj->old_velocity.y * 0.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
            px -= nx * 8.0f;
            py -= ny * 8.0f;
        }
    } else if (proj->type == 962) {
        /* Deerclops rubble. Projectile.cs 50879-50887 (critters lane):
         * twenty NewDustPerfect(Center + circ(16)*scale, 16, circ(2)). */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int k;
        for (k = 0; k < 20; k++) {
            float a, m, ox, oy, vx, vy;
            int32_t ds = 6000;
            a = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 50881u);
            m = (float)tr_rng_next_double(&sim->main_rand, 50881u);
            ox = (float)cos((double)a) * 16.0f * m * proj->scale;
            oy = (float)sin((double)a) * 16.0f * m * proj->scale;
            a = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 50881u);
            m = (float)tr_rng_next_double(&sim->main_rand, 50881u);
            vx = (float)cos((double)a) * 2.0f * m;
            vy = (float)sin((double)a) * 2.0f * m;
            rc = tr_npc_dust_new(sim, cx + ox, cy + oy, 0, 0, 16, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + ox, cy + oy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.1f,
                                              proj->velocity.y * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 100);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 38) {
        /* Harpy feather. Projectile.cs 55346-55350: ten dusts. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                 proj->width, proj->height, 42,
                                 proj->velocity.x * 0.1f, proj->velocity.y * 0.1f,
                                 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 83 || proj->type == 84 || proj->type == 100 || proj->type == 110
               || proj->type == 180 || proj->type == 257 || proj->type == 259
               || proj->type == 576 || proj->type == 577 || proj->type == 242
               || proj->type == 968 || proj->type == 285 || proj->type == 20
               || proj->type == 36 || proj->type == 104 || proj->type == 279
               || proj->type == 287 || proj->type == 207 || proj->type == 389
               || proj->type == 302 || proj->type == 357 || proj->type == 876) {
        /* Projectile.cs 55112-55114. Collision.HitTiles; sound skipped. */
        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 472) {
        /* Web spit. Projectile.cs 53128-53137. */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 30, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.45f, 0.45f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.9f,
                                              proj->velocity.y * 0.9f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 330) {
        /* Projectile.cs 54795-54800. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 0, proj->velocity.x * 0.4f,
                                 proj->velocity.y * 0.4f, 0, 0, 0, 0, 0, 0.75f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 69 || proj->type == 70 || proj->type == 621) {
        /* Holy / Unholy / Blood Water. Projectile.cs 56868-56908; the sound
         * is presentation. */
        int32_t k, dt = proj->type == 69 ? 33 : proj->type == 70 ? 52 : 266;

        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 13, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 30; k++) {
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, -2.0f, 0, 0, 0, 0, 0, 1.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 100);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 1.5f * 3.0f, vy * 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 497) {
        /* Projectile.cs 53300-53310. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t k;

        for (k = 0; k < 15; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, cx, cy, 10, 10, 27, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * 0.3f),
                                              -(proj->old_velocity.y * 0.3f));
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_scale_plus(
                sim, ds, (float)tr_rng_next_max(&sim->main_rand, 150, 53309u) * 0.001f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 318) {
        /* Projectile.cs 53856-53861. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 30, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 53859u) == 0) {
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (proj->type == 471 || proj->type == 532) {
        /* Projectile.cs 55315-55320 (the 21 / 471 / 532 arm). */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 26, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0.8f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 21 || proj->type == 583 || proj->type == 584) {
        /* Bone 21 (Projectile.cs 55315-55320), 583 (55321-55326) and the
         * Nurse's 584 (55327-55332, critters lane). Sound is presentation. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            if (proj->type == 21)
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 26, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0.8f, &ds);
            else if (proj->type == 583)
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 4, 0.0f, 0.0f, 100, 20, 250, 20, 240, 0.8f,
                                     &ds);
            else
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 4, 0.0f, 0.0f, 100, 250, 20, 120, 240, 0.8f,
                                     &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 323) {
        /* Projectile.cs 53782-53803. */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 7, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 53786u) == 0) {
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                vx *= 1.5f;
                vy *= 1.5f;
                vx -= proj->old_velocity.x * 0.5f;
                vy -= proj->old_velocity.y * 0.5f;
                vx *= 1.5f;
                vy *= 1.5f;
            } else {
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                vx *= 0.75f;
                vy *= 0.75f;
                vx -= proj->old_velocity.x * 0.25f;
                vy -= proj->old_velocity.y * 0.25f;
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 484) {
        /* Projectile.cs 52857-52865. Vector2 / 5f multiplies by 1 / 5. */
        int32_t k;

        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 78, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * (1.0f / 5.0f)),
                                              -(proj->old_velocity.y * (1.0f / 5.0f)));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.85f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 306) {
        /* Projectile.cs 55431-55461. Sound skipped. */
        int32_t k;

        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 184, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, 1.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 30; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 184, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.5f, 2.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, 0.8f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player) {
            int32_t n = tr_rng_next_range(&sim->main_rand, 2, 5, 55450u);
            int32_t pk = (int32_t)(proj - sim->projectiles);

            if (tr_rng_next_range(&sim->main_rand, 1, 101, 55451u) == 100)
                n = 15;
            for (k = 0; k < n; k++) {
                float vx = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 55455u) * 0.02f;
                float vy = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 55456u) * 0.02f;
                int32_t ps = -1;

                vx *= 10.0f;
                vy *= 10.0f;
                rc = tr_projectile_new(sim, proj->position.x, proj->position.y, vx, vy, 307,
                                       (int32_t)((double)proj->damage * 0.75),
                                       (float)(int32_t)((double)proj->knock_back * 0.35),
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
    } else if (proj->type == 928) {
        /* Projectile.cs 54001-54006. Color.White, scale 1.3. */
        int32_t k;

        for (k = 0; k < 25; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 5, proj->velocity.x, proj->velocity.y, 0, 255, 255,
                                 255, 255, 1.3f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 520) {
        /* Projectile.cs 53039-53047. Vector2 / 3f multiplies by 1 / 3. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 252, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 0, 0, 0, 0, 0, 0.75f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * (1.0f / 3.0f)),
                                              -(proj->old_velocity.y * (1.0f / 3.0f)));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 589) {
        /* Christmas ornament. Projectile.cs 53806-53831: FNA Red, Green
         * (0, 128, 0), Purple (128, 0, 128), Gold (255, 215, 0), White; A = 100. */
        static const uint8_t k_c[5][3] = {
            { 255, 0, 0 }, { 0, 128, 0 }, { 128, 0, 128 }, { 255, 215, 0 }, { 255, 255, 255 }
        };
        int32_t ci = 0, k;

        if (proj->ai[1] == 1.0f)
            ci = 1;
        if (proj->ai[1] == 2.0f)
            ci = 2;
        if (proj->ai[1] == 3.0f)
            ci = 3;
        if (proj->ai[1] == 4.0f)
            ci = 4;
        for (k = 0; k < 30; k++) {
            int32_t ds = 6000;
            float m;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 11, 0.0f, 0.0f, 0, k_c[ci][0], k_c[ci][1],
                                 k_c[ci][2], 100, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            m = 1.0f + (float)tr_rng_next_double(&sim->main_rand, 53825u) * 1.0f;
            rc = tr_npc_dust_scale_velocity(sim, ds, m, m);
            if (rc == TR_TICK_OK && k < 10) {
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 93) {
        /* Magic Dagger. Projectile.cs 54308-54317. */
        int32_t k;

        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 57, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            vx *= 2.0f;
            vy *= 2.0f;
            vy -= (float)tr_rng_next_double(&sim->main_rand, 54315u) * 1.5f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 408) {
        /* Mini Sharkron. Projectile.cs 53446-53464. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        static const float k_mul[3] = { 0.8f, 0.9f, 1.0f };
        int32_t k;

        for (k = 0; k < 15; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, cx - 10.0f, cy - 10.0f, 50, 50, 5, 0.0f, -2.0f, 0, 0, 0, 0,
                                 0, 1.0f, &ds);
            /* velocity /= 2f multiplies by 0.5. */
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 3; k++) {
            int32_t gs = 600;
            tr_tick_gore_t *g;

            rc = gore_new(sim, cx, cy, proj->velocity.x * k_mul[k], proj->velocity.y * k_mul[k],
                          584 + k, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            g = gore_slot_obj(sim, gs);
            if (g)
                g->time_left /= 10;
        }
    } else if (proj->type == 442) {
        /* Electrosphere missile. Projectile.cs 53237-53258. Sound skipped. */
        int32_t k, n = tr_rng_next_range(&sim->main_rand, 3, 7, 53239u);

        for (k = 0; k < n; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 135, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.my_player == proj->owner) {
            int32_t pk = (int32_t)(proj - sim->projectiles), q, ps = -1;
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            int32_t rx = (int32_t)cx - 40, ry = (int32_t)cy - 40;

            for (q = 0; q < 1000 && q < TR_TICK_SIM_PROJECTILE_CAP; q++) {
                tr_tick_projectile_t *o = &sim->projectiles[q];

                if (q == pk || !o->active || o->owner != proj->owner || o->type != 443)
                    continue;
                if (rect_intersects(tr_f32_to_i32(o->position.x), tr_f32_to_i32(o->position.y),
                                    o->width, o->height, rx, ry, 80, 80)) {
                    /* (Center - other.Center) / 5 multiplies by 1 / 5. */
                    float d = 1.0f / 5.0f;

                    o->ai[1] = 1.0f;
                    o->velocity.x = (cx - (o->position.x + (float)(o->width / 2))) * d;
                    o->velocity.y = (cy - (o->position.y + (float)(o->height / 2))) * d;
                    o->net_update = 1;
                }
            }
            rc = tr_projectile_new(sim, cx, cy, 0.0f, 0.0f, 443, proj->damage, 0.0f, proj->owner,
                                   0.0f, 0.0f, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                sim->projectiles[ps].crit += proj->crit;
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
            }
        }
    } else if (proj->type == 684) {
        /* Flying Dragon sonic boom. Projectile.cs 53161-53173. */
        int32_t k, n = tr_rng_next_range(&sim->main_rand, 15, 25, 53162u);
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        for (k = 0; k < n; k++) {
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f, px = 0.0f, py = 0.0f, m;

            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 60, 0.0f, 0.0f, 100, 255, 255, 255, 0, 1.3f,
                                 &ds);
            if (rc != TR_TICK_OK)
                return rc;
            m = 8.0f * (0.3f + 0.7f * rng_next_float(sim, 53166u));
            rc = tr_npc_dust_scale_velocity(sim, ds, m, m);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         1.3f + rng_next_float(sim, 53167u) * 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px + vx * 4.0f, py + vy * 4.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 459 || proj->type == 709) {
        /* Charged Blaster orb. Projectile.cs 53049-53082 (the 709 Sky Dragon's
         * Fury arm is not admitted). */
        int32_t num336 = 3, num337 = 10, num338 = 0, k;

        if (proj->scale >= 1.0f) {
            tr_projectile_resize(proj, 144, 144);
            num336 = 7;
            num337 = 30;
            num338 = 2;
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < num336 + num337; k++) {
            int32_t ds = 6000;
            int big = k >= num336;
            tr_tick_vec2_t rv;
            float m, cx, cy;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, big ? 226 : 31, 0.0f, 0.0f, big ? 0 : 100, 0, 0,
                                 0, 0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            rv = tr_rotated_by((float)(proj->width / 2), 0.0f,
                               6.2831854820251465
                                   * tr_rng_next_double(&sim->main_rand, big ? 53064u : 53059u));
            m = (float)tr_rng_next_double(&sim->main_rand, big ? 53064u : 53059u);
            cx = proj->position.x + (float)(proj->width / 2);
            cy = proj->position.y + (float)(proj->height / 2);
            rc = tr_npc_dust_set_vec2(sim, ds, "position", rv.x * m + cx, rv.y * m + cy);
            if (rc == TR_TICK_OK && big)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < num338; k++) {
            int32_t gs = 600, a, b, gt;
            float gx, gy, gvx = 0.0f, gvy = 0.0f;

            a = tr_rng_next_max(&sim->main_rand, 100, 53071u);
            gx = proj->position.x + (float)(proj->width * a) / 100.0f;
            b = tr_rng_next_max(&sim->main_rand, 100, 53071u);
            gy = proj->position.y + (float)(proj->height * b) / 100.0f;
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 53071u);
            rc = tr_npc_gore_new_slot(sim, gx - 10.0f, gy - 10.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
            if (rc != TR_TICK_OK)
                return rc;
            gvx *= 0.3f;
            gvy *= 0.3f;
            gvx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 53074u) * 0.05f;
            gvy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 53075u) * 0.05f;
            rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 709 && proj->owner == sim->world.my_player) {
            /* Sky Dragon's Fury shot: pull nearby Electrosphere missiles and
             * spawn a new one. Projectile.cs 53084-53105. Sound is
             * presentation, so the spawned 443's localAI[0] sound float is 0. */
            int num345;
            for (num345 = 0; num345 < 1000; num345++) {
                tr_tick_projectile_t *o;
                if (num345 == proj->who_am_i)
                    continue;
                if (num345 < 0 || num345 >= TR_TICK_SIM_PROJECTILE_CAP)
                    continue;
                o = &sim->projectiles[num345];
                if (!o->active || o->owner != proj->owner || o->type != 443)
                    continue;
                {
                    int ox = tr_f32_to_i32(o->position.x);
                    int oy = tr_f32_to_i32(o->position.y);
                    int ow = o->width, oh = o->height;
                    int vx = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) - 40;
                    int vy = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) - 40;
                    if (vx < ox + ow && vx + 80 > ox && vy < oy + oh && vy + 80 > oy) {
                        o->ai[1] = 1.0f;
                        o->velocity.x = (proj->position.x + (float)(proj->width / 2)
                                         - (o->position.x + (float)(o->width / 2))) / 5.0f;
                        o->velocity.y = (proj->position.y + (float)(proj->height / 2)
                                         - (o->position.y + (float)(o->height / 2))) / 5.0f;
                        o->net_update = 1;
                    }
                }
            }
            {
                int32_t ps = -1;
                int rc709 = tr_projectile_new(
                    sim, proj->position.x + (float)(proj->width / 2),
                    proj->position.y + (float)(proj->height / 2), 0.0f, 0.0f, 443,
                    proj->damage, 0.0f, proj->owner, 0.0f, 0.0f, 0.0f, &ps);
                if (rc709 != TR_TICK_OK)
                    return rc709;
                if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP)
                    sim->projectiles[ps].time_left =
                        30 * tr_rng_next_range(&sim->main_rand, 2, 6, 53087u);
            }
        }
    } else if (proj->type == 435 || proj->type == 436) {
        /* Martian bolts. Projectile.cs 53175-53185 (226) and 53211-53221 (220). */
        int32_t n = tr_rng_next_range(&sim->main_rand, 5, 10, proj->type == 435 ? 53176u : 53212u);
        int32_t k;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        for (k = 0; k < n; k++) {
            int32_t ds = 6000;
            float vx, vy, px, py;

            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, proj->type == 435 ? 226 : 220, 0.0f, 0.0f,
                                 100, 0, 0, 0, 0, 0.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 1.6f, vy * 1.6f - 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (cx - px) * 0.5f,
                                          py + (cy - py) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 639 || proj->type == 640) {
        /* Moon Lord arrow / trail. Projectile.cs 53139-53162. */
        int num352 = tr_rng_next_range(&sim->main_rand, 5, 10, 53140u);
        int num353;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        for (num353 = 0; num353 < num352; num353++) {
            int32_t ds = 6000;
            float vx, vy, px, py;
            int rc639 = tr_npc_dust_new(sim, cx, cy, 0, 0, 220, 0.0f, 0.0f, 100, 0, 0, 0, 0,
                                     0.5f, &ds);
            if (rc639 == TR_TICK_OK)
                rc639 = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc639 == TR_TICK_OK)
                rc639 = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 1.6f, vy * 1.6f - 1.0f);
            if (rc639 == TR_TICK_OK)
                rc639 = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc639 == TR_TICK_OK)
                rc639 = tr_npc_dust_set_vec2(sim, ds, "position", px + (cx - px) * 0.5f,
                                          py + (cy - py) * 0.5f);
            if (rc639 == TR_TICK_OK)
                rc639 = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc639 != TR_TICK_OK)
                return rc639;
        }
        if (proj->owner == sim->world.my_player && proj->type == 639) {
            /* Projectile.cs 53150-53161: ai[1] = num + 1, +1 more when the
             * spawn slot lands after the update-loop cursor. */
            int num355 = kill_time_left + 1;
            int32_t ps = -1;

            if (sim->world.projectile_update_loop_index < next_projectile_slot(sim)
                && sim->world.projectile_update_loop_index != -1)
                num355++;
            rc = tr_projectile_new(sim, proj->local_ai[0], proj->local_ai[1], proj->ai[0],
                                   proj->ai[1], 640, proj->damage, proj->knock_back,
                                   proj->owner, 0.0f, (float)num355, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                /* ApplyStatsFromSource(EntitySource_Parent(Projectile)).
                 * Projectile.TML.cs 145-160. */
                int32_t pk = (int32_t)(proj - sim->projectiles);

                sim->projectiles[ps].crit += proj->crit;
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
            }
        }
    } else if (proj->type == 638) {
        /* Moon Lord bullet. Projectile.cs 55195-55209. */
        int num697, num698;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        num697 = tr_rng_next_range(&sim->main_rand, 2, 5, 55198u);
        for (num698 = 0; num698 < num697; num698++) {
            int32_t ds = 6000;
            float vx, vy, px, py;
            int rc2 = tr_npc_dust_new(sim, cx, cy, 0, 0, 229, 0.0f, 0.0f, 100, 0, 0, 0, 0,
                                      1.0f, &ds);
            if (rc2 == TR_TICK_OK)
                rc2 = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc2 == TR_TICK_OK)
                rc2 = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 1.6f, vy * 1.6f - 1.0f);
            if (rc2 == TR_TICK_OK)
                rc2 = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc2 == TR_TICK_OK) {
                px -= 4.0f;
                py -= 4.0f;
                rc2 = tr_npc_dust_set_vec2(sim, ds, "position", px + (cx - px) * 0.5f,
                                           py + (cy - py) * 0.5f);
            }
            if (rc2 == TR_TICK_OK)
                rc2 = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc2 != TR_TICK_OK)
                return rc2;
        }
    } else if (proj->type == 937) {
        /* Volatile Gelatin Ball. Projectile.cs L51297-L51303;
         * NPC.AI_121_QueenSlime_GetDustColor (NPC.cs L33304-L33309) returns A=255. */
        int num63;
        for (num63 = 0; num63 < 12; num63++) {
            int32_t ds = 6000;
            float th = (float)num63 * 6.2831854820251465f
                + (float)tr_rng_next_double(&sim->main_rand, 51298u) * 3.1415927410125732f;
            float m = 3.0f + (float)tr_rng_next_double(&sim->main_rand, 51298u) * 0.5f;
            float sn = (float)sin((double)th);
            float cs = (float)cos((double)th);
            uint8_t cr, cg, cb;
            int rc937;

            tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
            rc937 = tr_npc_dust_new(sim, proj->position.x - 8.0f, proj->position.y - 8.0f,
                                 proj->width + 16, proj->height + 16, 31, -sn * m,
                                 cs * m, 40, cr, cg, cb, 255, 1.5f, &ds);
            if (rc937 == TR_TICK_OK)
                rc937 = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc937 != TR_TICK_OK)
                return rc937;
        }
    } else if (proj->type == 437 || proj->type == 299) {
        /* No Kill visual arm (Projectile.cs 50708-57060). */
    } else if (proj->type == 462) {
        /* Phantasmal Bolt. Projectile.cs 53223-53234 (critters lane). */
        int32_t n = tr_rng_next_range(&sim->main_rand, 5, 10, 53224u), k;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        for (k = 0; k < n; k++) {
            int32_t ds = 6000;
            float vx, vy, px, py;
            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 229, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 1.6f, vy * 1.6f - 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK) {
                px -= 1.0f * 4.0f;
                py -= 1.0f * 4.0f;
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (cx - px) * 0.5f,
                                          py + (cy - py) * 0.5f);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 581) {
        /* Alien Queen spit burst. Projectile.cs 52386-52396 (critters lane). */
        static const int32_t pick581[3] = { 229, 229, 161 };
        int k;
        for (k = 0; k < 30; k++) {
            int32_t ds = 6000, t = pick581[tr_rng_next_max(&sim->main_rand, 3, 52388u)];
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, t, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.25f + (float)tr_rng_next_double(&sim->main_rand, 52391u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 680) {
        /* DD2 Ballista bolt. Projectile.cs 51518-51539. Sound skipped.
         * SafeNormalize(Vector2.Zero): zero or NaN gives (0, 0). */
        float svx = proj->old_velocity.x, svy = proj->old_velocity.y;
        float dx, dy, cx680, cy680, inv680;
        int k;
        if ((svx == 0.0f && svy == 0.0f) || isnan(svx) || isnan(svy)) {
            svx = 0.0f;
            svy = 0.0f;
        } else {
            inv680 = 1.0f / (float)sqrt((double)(svx * svx + svy * svy));
            svx *= inv680;
            svy *= inv680;
        }
        dx = proj->position.x + svx * 16.0f;
        dy = proj->position.y + svy * 16.0f;
        for (k = 0; k < 16; k++) {
            int32_t ds = 6000;
            float dpx, dpy;
            if (tr_rng_next_max(&sim->main_rand, 2, 51523u) == 0) {
                dx -= svx * 8.0f;
                dy -= svy * 8.0f;
                continue;
            }
            rc = tr_npc_dust_new(sim, dx, dy, proj->width, proj->height, 11,
                                 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &dpx, &dpy);
            if (rc == TR_TICK_OK) {
                cx680 = proj->position.x + (float)(proj->width / 2);
                cy680 = proj->position.y + (float)(proj->height / 2);
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          (dpx + cx680) * 0.5f, (dpy + cy680) * 0.5f);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, svx * 0.4f, svy * 0.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
            dx -= svx * 8.0f;
            dy -= svy * 8.0f;
        }
        {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                 proj->width, proj->height, 11, 0.0f, 0.0f,
                                 0, 0, 0, 0, 0, 1.6f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, ds, "color", 255, 0, 0, 255);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 275 || proj->type == 276 || proj->type == 195
               || proj->type == 184) {
        /* Plantera seeds. Projectile.cs 53896-53901 (critters lane). Pygmy
         * Spear 195 shares the 184 arm (53890-53894): same 5 dust 7. */
        int k;
        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 7, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 467 || proj->type == 468) {
        /* Cultist fireballs. Projectile.cs 52747-52845 (critters lane):
         * grow to 176, Damage(), then dust and two gores. */
        int is467 = proj->type == 467, k, part;
        int dtype = is467 ? 6 : 27;
        const double pi_d = 3.1415927410125732;
        float cx, cy;
        tr_projectile_resize(proj, 176, 176);
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        for (part = 0; part < 4; part++) {
            /* part 0: 4 smoke; 1: fire pairs; 2: fire ring; 3: smoke ring. */
            int n = part == 0 ? 4 : part == 1 ? (is467 ? 30 : 20) : 10;
            for (k = 0; k < n; k++) {
                int pair;
                for (pair = 0; pair < (part == 1 ? 2 : 1); pair++) {
                    int32_t ds = 6000, dt, al;
                    float sc, ux, uy, a, b, m;
                    if (part == 0) { dt = 31; al = 100; sc = 1.5f; }
                    else if (part == 1) { dt = dtype; al = pair == 0 ? 200 : 100; sc = pair == 0 ? 3.7f : 1.5f; }
                    else if (part == 2) { dt = dtype; al = 0; sc = 2.7f; }
                    else { dt = 31; al = 0; sc = 1.5f; }
                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, dt, 0.0f, 0.0f, al, 0, 0, 0, 0, sc, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                    a = (float)0.0f;
                    {
                        double rr = tr_random_rotation(sim, pi_d, 52754u);
                        tr_tick_vec2_t u0;
                        if (part <= 1) {
                            /* UnitY.RotatedByRandom(pi) * NextDouble * width / 2f. */
                            u0 = tr_rotated_by(0.0f, 1.0f, rr);
                            ux = u0.x;
                            uy = u0.y;
                            m = (float)tr_rng_next_double(&sim->main_rand, 52754u);
                            ux *= m;
                            uy *= m;
                        } else {
                            /* UnitX.RotatedByRandom(pi).RotatedBy(velocity.ToRotation()). */
                            float vr = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
                            u0 = tr_rotated_by(1.0f, 0.0f, rr);
                            u0 = tr_rotated_by(u0.x, u0.y, (double)vr);
                            ux = u0.x;
                            uy = u0.y;
                        }
                    }
                    (void)a;
                    b = (float)proj->width;
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + ux * b / 2.0f,
                                              cy + uy * b / 2.0f);
                    if (rc == TR_TICK_OK && part >= 1)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK && part >= 1) {
                        float mul = (part == 1 && pair == 1) ? 2.0f : 3.0f;
                        rc = tr_npc_dust_scale_velocity(sim, ds, mul, mul);
                    }
                    if (rc == TR_TICK_OK && part == 1 && pair == 1)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.5f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        for (k = 0; k < 2; k++) {
            int32_t gx = tr_rng_next_max(&sim->main_rand, 100, 52789u);
            int32_t gy = tr_rng_next_max(&sim->main_rand, 100, 52789u);
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 52789u);
            int32_t gs = 600;
            tr_tick_gore_t *g;
            double r1, r2;
            float c, s, ux, uy, m;
            rc = tr_npc_gore_new(sim,
                                 proj->position.x + (float)(proj->width * gx) / 100.0f - 1.0f * 10.0f,
                                 proj->position.y + (float)(proj->height * gy) / 100.0f - 1.0f * 10.0f,
                                 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            r1 = tr_rng_next_double(&sim->main_rand, 52790u) * pi_d;
            r2 = tr_rng_next_double(&sim->main_rand, 52790u) * pi_d;
            c = (float)cos(r1 - r2);
            s = (float)sin(r1 - r2);
            ux = 0.0f * c - 1.0f * s;
            uy = 0.0f * s + 1.0f * c;
            m = (float)tr_rng_next_double(&sim->main_rand, 52790u);
            g = tr_tick_gore_slot(sim, gs);
            {
                float dvx = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52793u) * 0.05f;
                float dvy = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52794u) * 0.05f;
                if (g) {
                    g->position[0] = cx + ux * m * (float)proj->width / 2.0f;
                    g->position[1] = cy + uy * m * (float)proj->width / 2.0f;
                    g->velocity[0] = g->velocity[0] * 0.3f + dvx;
                    g->velocity[1] = g->velocity[1] * 0.3f + dvy;
                }
            }
        }
    } else if (proj->type == 920 || proj->type == 921 || proj->type == 926) {
        /* Queen Slime spikes. Projectile.cs 51273-51295 (critters lane). */
        int k, n = proj->type == 920 ? 6 : proj->type == 921 ? 12 : 22;
        const float tau = 6.2831855f;
        for (k = 0; k < n; k++) {
            float ang = (float)k * tau + rng_next_float(sim, 51275u) * tau * 0.5f;
            float mag = (proj->type == 920 ? 2.0f : 3.0f) + rng_next_float(sim, 51275u) * 0.5f;
            float c = (float)cos((double)ang), sn = (float)sin((double)ang);
            float vx = (0.0f * c - 1.0f * sn) * mag;
            float vy = (0.0f * sn + 1.0f * c) * mag;
            int32_t ds = 6000;
            if (proj->type == 926) {
                uint8_t cr, cg, cb;
                tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
                rc = tr_npc_dust_new(sim, proj->position.x - 8.0f, proj->position.y - 8.0f,
                                     proj->width + 16, proj->height + 16, 31, vx, vy, 40,
                                     cr, cg, cb, 255, 1.5f, &ds);
            } else {
                float sx = 1.0f * (float)tr_rng_next_double(&sim->main_rand, 51276u) + 0.0f;
                float sy = 1.0f * (float)tr_rng_next_double(&sim->main_rand, 51276u) + 0.0f;
                float px = proj->position.x + (float)proj->width * sx;
                float py = proj->position.y + (float)proj->height * sy;
                if (proj->type == 920)
                    rc = tr_npc_dust_new(sim, px, py, 4, 4, 4, vx, vy, 80, 78, 136, 255, 150,
                                         1.5f, &ds);
                else
                    rc = tr_npc_dust_new(sim, px, py, 6, 6, 243, vx, vy, 80, 0, 0, 0, 0,
                                         1.5f, &ds);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 81 || proj->type == 82 || proj->type == 174
               || proj->type == 176 || proj->type == 498 || proj->type == 98
               || proj->type == 1 || proj->type == 980 || proj->type == 2
               || proj->type == 605) {
        /* Projectile.cs 53660 (81) and 54745-54749 (82): ten dusts (real,
         * critters lane); types 174 and 176 have no Kill visual arm. Sound
         * is presentation. */
        int k;
        for (k = 0; k < 10 && proj->type != 174 && proj->type != 176 && proj->type != 605; k++) {
            int32_t ds = 6000;
            if (proj->type == 81 || proj->type == 98 || proj->type == 1 || proj->type == 980) /* Projectile.cs 53660 */
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 7, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            else
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type != 24 && proj->type != 594
               && proj->type != 374 && proj->type != 376 && proj->type != 682
               && proj->type != 662 && proj->type != 671 && proj->type != 675 && proj->type != 676 && proj->type != 681 && proj->type != 685 && proj->type != 686 && proj->type != 687 && proj->type != 326 && proj->type != 327 && proj->type != 328 && proj->type != 329 && proj->type != 352 && proj->type != 325 && proj->type != 348 && proj->type != 350 && proj->type != 349 && proj->type != 345 && proj->type != 346 && proj->type != 347 && proj->type != 162 && proj->type != 166 && proj->type != 242 && proj->type != 265 && proj->type != 355 && proj->type != 336 && proj->type != 337 && proj->type != 819 && proj->type != 660 && proj->type != 503 && proj->type != 968 && proj->type != 876 && proj->type != 587 && proj->type != 304 && !(proj->type >= 424 && proj->type <= 426) && proj->type != 645
                   && proj->type != 672 && proj->type != 673 && proj->type != 674 && proj->type != 713
               && proj->type != 50
               && proj->type != 538 && proj->type != 622 && proj->type != 593 /* no Kill visual arm (critters lane) */
               && !tr_projectile_style3_supported_type(proj->type)
               && !tr_projectile_style4_supported_type(proj->type)
               && !tr_projectile_style7_supported_type(proj->type)
               && !tr_projectile_style12_supported_type(proj->type)
               && !tr_projectile_style13_supported_type(proj->type)
               && !tr_projectile_style15_supported_type(proj->type)
               && !tr_projectile_style17_supported_type(proj->type)
               && !tr_projectile_style23_supported_type(proj->type)
               && !tr_projectile_style24_supported_type(proj->type)
               && !tr_projectile_style26_supported_type(proj->type)
               && !tr_projectile_style33_supported_type(proj->type)
               && !tr_projectile_style48_supported_type(proj->type)
               && !tr_projectile_style62_supported_type(proj->type)
                   && !tr_projectile_style63_supported_type(proj->type)
                   && !tr_projectile_style67_supported_type(proj->type)
                   && !tr_projectile_style71_supported_type(proj->type)
                   && !tr_projectile_style76_supported_type(proj->type)
                   && !tr_projectile_style96_supported_type(proj->type)
                   && !tr_projectile_style99_supported_type(proj->type)
                   && !tr_projectile_style100_supported_type(proj->type)
                   && !tr_projectile_style61_supported_type(proj->type)
                   /* 755 / 946: no Kill visual (Projectile.cs 50708-57404). */
                   && !tr_projectile_style156_supported_type(proj->type)
                   /* Molotov fire 400-402: no Kill visual either. */
                   && !(proj->type >= 400 && proj->type <= 402)
                   /* 300 and 504 / 954 / 979: no Kill arm (50708-57404). */
                   && proj->type != 300 && proj->type != 504 && proj->type != 954
                   && proj->type != 979
                   /* AI_001 88, 248, 592: no Kill arm. */
                   && proj->type != 88 && proj->type != 248 && proj->type != 592
                   /* AI_014 53, 185, 196, 450, 480, 515: no Kill arm either. */
                   && proj->type != 53 && proj->type != 185 && proj->type != 196 && proj->type != 473
                   && proj->type != 450 && proj->type != 480 && proj->type != 515
                   /* Football 861: only the owner-block item drop (57365). */
                   && proj->type != 861
                   /* Saucer deathray 447 and Ray Gunner laser 438: no Kill arm. */
                   && proj->type != 447 && proj->type != 438
                   /* Flairon 404: no Kill arm. */
                   && proj->type != 404
                   /* Mechanic wrench 582, Golfer's ball 721: no Kill arm (critters lane). */
                   && proj->type != 582 && proj->type != 721
                   /* Sandnado 657: no Kill arm (critters lane). Power
                    * sphere 656: none either (Projectile.cs 50708-57404). */
                   && proj->type != 657 && proj->type != 656
                   /* Plantera thorn ball 277: no Kill arm (Projectile.cs 50708-57042). */
                   && proj->type != 277
                   /* Trap blade 186, flame trap 187, Magical Harp 434,
                    * Ancient Doom 565, Solar Eruption pillar 607: no Kill
                    * arm (Projectile.cs 50708-57404). */
                   && proj->type != 186 && proj->type != 187
                   && proj->type != 434 && proj->type != 565 && proj->type != 607
                   /* AI_174 pets 881-893 etc.: Main.projPet, no Kill arm
                    * (Projectile.cs 54307 skips pets). */
                   && !tr_projectile_style174_supported_type(proj->type)
                   /* AI_120 Stardust Guardian (623): Main.projPet[623] = true
                    * (Main.cs 8014), no Kill arm (Projectile.cs 50708-57405;
                    * 54307 skips pets). */
                   && !tr_projectile_style120_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 50708",
                                (int)proj->type);
    }
    if (proj->owner == sim->world.my_player) {
        /* Projectile.cs 57066-57370. Type 12 fallen-star drop. */
        if (proj->type == 12 && proj->damage > 500 && !sim->world.remix_world) {
            /* Item.NewItem leaves newAndShiny. Projectile.cs 57066, Item.cs 50562. */
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, 75, 1, 2);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (tr_projectile_style35_supported_type(proj->type)) {
            rc = style35_kill_drop(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (proj->type == 378) {
            /* Spider egg hatches 379. Projectile.cs 57385-57397.
             * GetProjectileSource_FromThis stacks parent crit / armor pen
             * (Projectile.TML.cs 143-159). */
            int32_t num1027 = tr_rng_next_range(&sim->main_rand, 2, 4, 57386u);
            int32_t k;

            if (tr_rng_next_max(&sim->main_rand, 5, 57387u) == 0)
                num1027++;
            for (k = 0; k < num1027; k++) {
                float x2 = proj->velocity.x, y8 = proj->velocity.y;
                int32_t ps = 1000;
                size_t pk = (size_t)(proj - sim->projectiles);

                x2 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 57393u) * 0.01f;
                y8 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 57394u) * 0.01f;
                rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2),
                                       proj->position.y + (float)(proj->height / 2), x2, y8, 379,
                                       proj->damage, proj->knock_back, proj->owner, 0.0f, 0.0f,
                                       0.0f, &ps);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                    sim->projectiles[ps].crit += proj->crit;
                    sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                    sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                    sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                }
            }
        } else if (proj->type == 861) {
            /* Projectile.cs 57365. Football item 4743; nothing after NewItem, so
             * newAndShiny stays as Item.cs 50562 left it. */
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, 4743, 1, 2);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (proj->type == 69 || proj->type == 70 || proj->type == 621) {
            /* Projectile.cs 57372-57383: WorldGen.Convert(i, j, type, size 4). */
            int32_t i2 = (int32_t)(proj->position.x + (float)(proj->width / 2)) / 16;
            int32_t j2 = (int32_t)(proj->position.y + (float)(proj->height / 2)) / 16;

            rc = tr_tick_worldgen_convert(sim, i2, j2,
                                          proj->type == 69 ? 2 : proj->type == 70 ? 1 : 4, 4);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (proj->type == 155) {
            /* Projectile.cs 57362. Beach Ball item 859; newAndShiny untouched. */
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, 859, 1, 2);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (tr_projectile_style10_supported_type(proj->type)) {
            /* Projectile.cs 57144-57312. noDropItem false. */
            if (!proj->no_drop_item) {
                rc = kill_style10_place(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (tr_projectile_style105_supported_type(proj->type)) {
            /* Spore Sac cloud: spawn one spore gas unless the AI expired
             * it (ai[1] set). Projectile.cs 52673-52679. The two draws on
             * 52674 share the line's site. */
            if (proj->ai[1] == 0.0f) {
                float vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52674u);
                float vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52674u);
                int32_t gas_type = tr_rng_next_range(&sim->main_rand, 569, 572, 52677u);
                float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                int32_t ps;

                rc = tr_projectile_new(sim,
                                       proj->position.x + (float)(proj->width / 2),
                                       proj->position.y + (float)(proj->height / 2),
                                       vx * inv * 0.3f, vy * inv * 0.3f, gas_type,
                                       proj->damage, 0.0f, proj->owner, 0.0f, 0.0f,
                                       0.0f, &ps);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (proj->type != 1 && proj->type != 2 && proj->type != 9
                   /* Classic ammo: no owner-block arm (Projectile.cs 57066-57480). */
                   && proj->type != 4 && proj->type != 5 && proj->type != 20
                   && proj->type != 36 && proj->type != 41 && proj->type != 51
                   && proj->type != 117 && proj->type != 172 && proj->type != 289 && proj->type != 178
                   /* Boulder of Earth: no owner-block arm. */
                   && proj->type != 261 && proj->type != 459 && proj->type != 277
                   && proj->type != 474 && proj->type != 507 && proj->type != 981
                   && proj->type != 469 && proj->type != 485 && proj->type != 1006
                   && proj->type != 103 && proj->type != 104 && proj->type != 120
                   && proj->type != 278 && proj->type != 279 && proj->type != 282
                   && proj->type != 283 && proj->type != 284 && proj->type != 287
                   && proj->type != 495 && proj->type != 91 && proj->type != 92
                   && proj->type != 89 && proj->type != 207 && proj->type != 225
                   && proj->type != 285 && proj->type != 286 && proj->type != 837
                   && !(proj->type >= 158 && proj->type <= 161)
                   && proj->type != 12 && proj->type != 955 && proj->type != 81 && proj->type != 82
                   && proj->type != 174 && proj->type != 176 && proj->type != 508
                   && proj->type != 38 && proj->type != 498 && proj->type != 501
                   && proj->type != 240 && proj->type != 681 && proj->type != 662
                   && proj->type != 685 && proj->type != 686 && proj->type != 687 && proj->type != 326 && proj->type != 327 && proj->type != 328 && proj->type != 329 && proj->type != 352 && proj->type != 325 && proj->type != 348 && proj->type != 350 && proj->type != 349 && proj->type != 345 && proj->type != 346 && proj->type != 347 && proj->type != 162 && proj->type != 166 && proj->type != 242 && proj->type != 265 && proj->type != 355 && proj->type != 336 && proj->type != 337 && proj->type != 819 && proj->type != 660 && proj->type != 503 && proj->type != 968 && proj->type != 876 && proj->type != 587 && proj->type != 304 && !(proj->type >= 424 && proj->type <= 426) && proj->type != 645 && proj->type != 671 && proj->type != 675 && proj->type != 676 && proj->type != 672
                   && proj->type != 673 && proj->type != 674 && proj->type != 713
                   && proj->type != 83 && proj->type != 84 && proj->type != 100
                   && proj->type != 275 && proj->type != 276
                   && proj->type != 110 && proj->type != 180
                   && proj->type != 257
                   && proj->type != 14 && proj->type != 3 && proj->type != 48
                   && proj->type != 24 && proj->type != 50 && proj->type != 80
                   /* Bone Glove skull 532, Moon Lord bullet/arrows 638-640,
                    * Sky Dragon's Fury shot 709, Volatile Gelatin Ball 937:
                    * no owner-block drop arm (Projectile.cs 57066-57480). */
                   && proj->type != 532 && proj->type != 638 && proj->type != 639
                   && proj->type != 640 && proj->type != 709 && proj->type != 937
                   && !tr_projectile_style3_supported_type(proj->type)
                   && !tr_projectile_style4_supported_type(proj->type)
                   && !tr_projectile_style7_supported_type(proj->type)
                   && !tr_projectile_style8_supported_type(proj->type)
                   && !tr_projectile_style9_supported_type(proj->type)
                   && !tr_projectile_style11_supported_type(proj->type)
                   && !tr_projectile_style12_supported_type(proj->type)
                   && !tr_projectile_style13_supported_type(proj->type)
                   && !tr_projectile_style15_supported_type(proj->type)
                   && !tr_projectile_style16_supported_type(proj->type)
                   && !tr_projectile_style17_supported_type(proj->type)
                   && !tr_projectile_style18_supported_type(proj->type)
                   && !tr_projectile_style19_supported_type(proj->type)
                   && !tr_projectile_style20_supported_type(proj->type)
                   && !tr_projectile_style21_supported_type(proj->type)
                   && !tr_projectile_style23_supported_type(proj->type)
                   && !tr_projectile_style24_supported_type(proj->type)
                   && !tr_projectile_style25_supported_type(proj->type)
                   && !tr_projectile_style26_supported_type(proj->type)
                   && !tr_projectile_style27_supported_type(proj->type)
                   && !tr_projectile_style28_supported_type(proj->type)
                   && !tr_projectile_style29_supported_type(proj->type)
                   && !tr_projectile_style6_supported_type(proj->type)
                   && !tr_projectile_style30_supported_type(proj->type)
                   && !tr_projectile_style31_supported_type(proj->type)
                   && !tr_projectile_style32_supported_type(proj->type)
                   && !tr_projectile_style33_supported_type(proj->type)
                   && !tr_projectile_style34_supported_type(proj->type)
                   && !tr_projectile_style36_supported_type(proj->type)
                   && !tr_projectile_style39_supported_type(proj->type)
                   && !tr_projectile_style140_supported_type(proj->type)
                   && !tr_projectile_style141_supported_type(proj->type)
                   && !tr_projectile_style142_supported_type(proj->type)
                   && !tr_projectile_style114_supported_type(proj->type) && proj->type != 601
                   && !tr_projectile_style123_supported_type(proj->type)
                   && !tr_projectile_style126_supported_type(proj->type)
                   && !tr_projectile_style40_supported_type(proj->type)
                   && !tr_projectile_style41_supported_type(proj->type)
                   && !tr_projectile_style42_supported_type(proj->type)
                   && !tr_projectile_style43_supported_type(proj->type)
                   && !tr_projectile_style44_supported_type(proj->type)
                   && !tr_projectile_style45_supported_type(proj->type)
                   && !tr_projectile_style46_supported_type(proj->type)
                   && !tr_projectile_style48_supported_type(proj->type)
                   && !tr_projectile_style49_supported_type(proj->type)
                   && !tr_projectile_style50_supported_type(proj->type)
                   && !tr_projectile_style51_supported_type(proj->type)
                   && !tr_projectile_style52_supported_type(proj->type)
                   && !tr_projectile_style53_supported_type(proj->type)
                   && !tr_projectile_style54_supported_type(proj->type)
                   && !tr_projectile_style55_supported_type(proj->type)
                   && !tr_projectile_style57_supported_type(proj->type)
                   && !tr_projectile_style59_supported_type(proj->type)
                   && !tr_projectile_style62_supported_type(proj->type)
                   && !tr_projectile_style63_supported_type(proj->type)
                   && !tr_projectile_style65_supported_type(proj->type)
                   && !tr_projectile_style67_supported_type(proj->type)
                   && !tr_projectile_style68_supported_type(proj->type)
                   && !tr_projectile_style70_supported_type(proj->type)
                   && !tr_projectile_style71_supported_type(proj->type)
                   && !tr_projectile_style72_supported_type(proj->type)
                   && !tr_projectile_style77_supported_type(proj->type)
                   && !tr_projectile_style80_supported_type(proj->type)
                   && !tr_projectile_style76_supported_type(proj->type)
                   && !tr_projectile_style78_supported_type(proj->type)
                   && !tr_projectile_style84_supported_type(proj->type)
                   && !tr_projectile_style86_supported_type(proj->type)
                   && !tr_projectile_style87_supported_type(proj->type)
                   && !tr_projectile_style93_supported_type(proj->type)
                   && !tr_projectile_style96_supported_type(proj->type)
                   && !tr_projectile_style95_supported_type(proj->type)
                   && !tr_projectile_style94_supported_type(proj->type)
                   && !tr_projectile_style99_supported_type(proj->type)
                   && !tr_projectile_style100_supported_type(proj->type)
                   && !tr_projectile_style113_supported_type(proj->type)
                   && !tr_projectile_style10_supported_type(proj->type)
                   && !tr_projectile_style58_supported_type(proj->type)
                   && !tr_projectile_style124_supported_type(proj->type)
                   && !tr_projectile_style139_supported_type(proj->type)
                   && !tr_projectile_style75_supported_type(proj->type)
                   && !tr_projectile_style91_supported_type(proj->type)
                   && !tr_projectile_style111_supported_type(proj->type)
                   && !tr_projectile_style121_supported_type(proj->type)
                   && !tr_projectile_style124_supported_type(proj->type)
                   && !tr_projectile_style130_supported_type(proj->type)
                   && !tr_projectile_style131_supported_type(proj->type)
                   && !tr_projectile_style134_supported_type(proj->type)
                   && !tr_projectile_style135_supported_type(proj->type)
                   && !tr_projectile_style098_supported_type(proj->type)
                   && !tr_projectile_style107_supported_type(proj->type)
                   && !tr_projectile_style103_supported_type(proj->type)
                   && !tr_projectile_style122_supported_type(proj->type)
                   && !tr_projectile_style082_supported_type(proj->type)
                   && !tr_projectile_style081_supported_type(proj->type)
                   && !tr_projectile_style097_supported_type(proj->type)
                   && !tr_projectile_style118_supported_type(proj->type)
                   && !tr_projectile_style083_supported_type(proj->type)
                   && !tr_projectile_style085_supported_type(proj->type)
                   && !tr_projectile_style136_supported_type(proj->type)
                   && !tr_projectile_style56_supported_type(proj->type)
                   && !tr_projectile_style194_supported_type(proj->type)
                   && !tr_projectile_style137_supported_type(proj->type)
                   && !tr_projectile_style138_supported_type(proj->type)
                   && !tr_projectile_style157_supported_type(proj->type)
                   && !tr_projectile_style161_supported_type(proj->type)
                   && !tr_projectile_style163_supported_type(proj->type)
                   && !tr_projectile_style147_supported_type(proj->type)
                   && !tr_projectile_style148_supported_type(proj->type)
                   && !tr_projectile_style159_supported_type(proj->type)
                   && !tr_projectile_style160_supported_type(proj->type)
                   && !tr_projectile_style153_supported_type(proj->type)
                   && !tr_projectile_style149_supported_type(proj->type)
                   && !tr_projectile_style189_supported_type(proj->type)
                   && !tr_projectile_style194_supported_type(proj->type)
                   && !tr_projectile_style145_supported_type(proj->type)
                   && !tr_projectile_style152_supported_type(proj->type)
                   && !tr_projectile_style151_supported_type(proj->type)
                   && !tr_projectile_style154_supported_type(proj->type)
                   && !tr_projectile_style167_supported_type(proj->type)
                   && !tr_projectile_style175_supported_type(proj->type)
                   && !tr_projectile_style178_supported_type(proj->type)
                   && !tr_projectile_style179_supported_type(proj->type)
                   && !tr_projectile_style180_supported_type(proj->type)
                   && !tr_projectile_style155_supported_type(proj->type)
                   && !tr_projectile_style166_supported_type(proj->type)
                   && !tr_projectile_style176_supported_type(proj->type)
                   && !tr_projectile_style181_supported_type(proj->type)
                   && !tr_projectile_style185_supported_type(proj->type)
                   && !tr_projectile_style186_supported_type(proj->type)
                   && !tr_projectile_style177_supported_type(proj->type)
                   && !tr_projectile_style184_supported_type(proj->type)
                   && !tr_projectile_style169_supported_type(proj->type)
                   && !tr_projectile_style172_supported_type(proj->type)
                   && !tr_projectile_style173_supported_type(proj->type)
                   && !tr_projectile_style188_supported_type(proj->type)
                   && !tr_projectile_style192_supported_type(proj->type)
                   && !tr_projectile_style171_supported_type(proj->type)
                   && !tr_projectile_style193_supported_type(proj->type)
                   && !tr_projectile_style195_supported_type(proj->type)
                   && !tr_projectile_style156_supported_type(proj->type)
                   && !tr_projectile_style158_supported_type(proj->type)
                   && !tr_projectile_style162_supported_type(proj->type)
                   && !tr_projectile_style164_supported_type(proj->type)
                   && !tr_projectile_style168_supported_type(proj->type)
                   && !tr_projectile_style174_supported_type(proj->type)
                   && !tr_projectile_style120_supported_type(proj->type)
                   && !tr_projectile_style183_supported_type(proj->type)
                   && !tr_projectile_style187_supported_type(proj->type)
                   && !tr_projectile_style190_supported_type(proj->type)
                   && !tr_projectile_style191_supported_type(proj->type)
                   && !tr_projectile_style182_supported_type(proj->type)
                   && !tr_projectile_style58_supported_type(proj->type)
                   && !tr_projectile_style165_supported_type(proj->type)
                   && !tr_projectile_style170_supported_type(proj->type)
                   && !tr_projectile_style73_supported_type(proj->type)
                   && !tr_projectile_style92_supported_type(proj->type)
                   && !tr_projectile_style117_supported_type(proj->type)
                   && !tr_projectile_style144_supported_type(proj->type)
                   && !tr_projectile_style0_supported_type(proj->type)
                   && !tr_projectile_style066_supported_type(proj->type)
                   && !tr_projectile_style088_supported_type(proj->type)
                   && !tr_projectile_style102_supported_type(proj->type)
                   && !tr_projectile_style106_supported_type(proj->type)
                   && !tr_projectile_style108_supported_type(proj->type)
                   && !tr_projectile_style112_supported_type(proj->type)
                   && !proj->bobber
                   && !tr_projectile_style61_supported_type(proj->type)
                   /* Hornet stinger: no owner-only Kill arm (critters lane). */
                   && proj->type != 55 && proj->type != 572 && proj->type != 719 && proj->type != 962
                   /* Queen Slime spikes: no owner-only Kill arm (critters lane). */
                   && proj->type != 920 && proj->type != 921 && proj->type != 926
                   && proj->type != 605 && proj->type != 763 && proj->type != 772
                   && proj->type != 585 && proj->type != 270
                   && proj->type != 467 && proj->type != 468 && proj->type != 259
                   && proj->type != 526 && proj->type != 576 && proj->type != 577
                   && proj->type != 581 && proj->type != 538 && proj->type != 462 && proj->type != 622 && proj->type != 593
                   && proj->type != 38
                   && proj->type != 38 && proj->type != 594
                   && proj->type != 374 && proj->type != 376 && proj->type != 682
                   && proj->type != 662 && proj->type != 671 && proj->type != 675 && proj->type != 676 && proj->type != 681 && proj->type != 685 && proj->type != 686 && proj->type != 687 && proj->type != 326 && proj->type != 327 && proj->type != 328 && proj->type != 329 && proj->type != 352 && proj->type != 325 && proj->type != 348 && proj->type != 350 && proj->type != 349 && proj->type != 345 && proj->type != 346 && proj->type != 347 && proj->type != 162 && proj->type != 166 && proj->type != 242 && proj->type != 265 && proj->type != 355 && proj->type != 336 && proj->type != 337 && proj->type != 819 && proj->type != 660 && proj->type != 503 && proj->type != 968 && proj->type != 876 && proj->type != 587 && proj->type != 304 && !(proj->type >= 424 && proj->type <= 426) && proj->type != 645
                   && proj->type != 672 && proj->type != 673 && proj->type != 674 && proj->type != 713
                   /* Dart trap dart: no owner-only Kill arm (wire-plate-dart). */
                   && proj->type != 98
                   /* AI_001 rockets and bolts: no owner-only Kill arm (57066-57370). */
                   && proj->type != 616 && proj->type != 706 && proj->type != 661
                   && proj->type != 634 && proj->type != 635 && proj->type != 710 && proj->type != 711
                   && proj->type != 814 && proj->type != 811
                   && proj->type != 518
                   /* Star cloak stars: no owner-only Kill arm (Player.cs:31861);
                    * 723's own starCloakCooldown drop is in its 54472 arm. */
                   && !(proj->type >= 723 && proj->type <= 726)
                   /* Wire kite 651 (aiStyle 125): no type or aiStyle arm
                    * in the owner block (Projectile.cs 57066-57600). */
                   && proj->type != 651
                   /* Golf club helper 722 (aiStyle 150): no type or aiStyle
                    * arm in the owner block either. */
                   && proj->type != 722 && proj->type != 492
                   /* Hostile AI_001 shots: no owner-block arm. */
                   && proj->type != 184 && proj->type != 980 && proj->type != 285
                   && proj->type != 299 && proj->type != 472
                   && !(proj->type >= 435 && proj->type <= 437)
                   /* Pygmy Spear 195: no arm in the owner block either. */
                   && proj->type != 195
                   /* Scutlix laser 606: no owner-block arm either. */
                   && proj->type != 606
                   /* Mini Sharkron 408: no owner-block arm either. */
                   && proj->type != 408
                   /* Thrown bones 21 / 583 and Magic Dagger 93: no owner-block arm. */
                   && proj->type != 21 && proj->type != 583 && proj->type != 93
                   && proj->type != 520 && proj->type != 589 && proj->type != 306
                   && proj->type != 54 && proj->type != 599 && proj->type != 909
                   && proj->type != 330 && proj->type != 497 && proj->type != 318
                   && proj->type != 471 && proj->type != 300 && proj->type != 504
                   && proj->type != 954 && proj->type != 979
                   && proj->type != 88 && proj->type != 248 && proj->type != 302
                   && proj->type != 323 && proj->type != 389 && proj->type != 484
                   && proj->type != 592
                   /* AI_014 thrown lights and 928: no owner-block arm. */
                   && proj->type != 53 && proj->type != 185 && proj->type != 196 && proj->type != 473
                   && proj->type != 450 && proj->type != 480 && proj->type != 515
                   && proj->type != 928
                   /* Beenade 183, Seedler Nut 483 and Stynger shrapnel 249
                    * (57066-57600 has no arm). */
                   && proj->type != 183 && proj->type != 483 && proj->type != 249
                   && proj->type != 370 && proj->type != 371 && proj->type != 936
                   && proj->type != 267 && proj->type != 357 && proj->type != 344 && proj->type != 246
                   && proj->type != 311 && proj->type != 312
                   && proj->type != 477 && proj->type != 478 && proj->type != 479
                   && proj->type != 447 && proj->type != 659 && proj->type != 438 && proj->type != 684 && proj->type != 442 && proj->type != 404
                   && proj->type != 659
                   /* Molotov fire 400-402: no owner-block arm. */
                   && !(proj->type >= 400 && proj->type <= 402)
                   /* Santank rocket 930: not in the ExplodeTiles list (57089). */
                   && proj->type != 930
                   /* MinecartMechLaser 591: no owner-block arm. */
                   && proj->type != 591
                   /* Flying Knife 491: no owner-block arm. */
                   && proj->type != 491
                   /* Magnet Sphere 254: no owner-block arm. */
                   && proj->type != 254
                   /* Medusa head 535 and ray 536: no owner-block arm. */
                   && proj->type != 535 && proj->type != 536
                   /* Sharknado / Cthulhunado 384 / 386: no owner-block arm. */
                   && proj->type != 384 && proj->type != 386
                   /* Water / Slime Gun 358 / 406: no owner-block arm. */
                   && proj->type != 358 && proj->type != 406
                   /* 712: no owner-block arm. */
                   && proj->type != 712 && proj->type != 1012 && proj->type != 510
                   && proj->type != 868 && proj->type != 869 && proj->type != 996
                   && proj->type != 604
                   /* Saucer turret laser 449: no owner-block arm (critters lane). */
                   && proj->type != 449 && proj->type != 440
                   /* 582 wrench, 721 golf ball, 657/658 sandnado: no owner-block
                    * arm (critters lane). */
                   && proj->type != 582 && proj->type != 721
                   && proj->type != 657 && proj->type != 658 && proj->type != 277
                   && proj->type != 656
                   && proj->type != 584
                   /* SporeTrap 567 / SporeTrap2 568: no owner-block arm
                    * (57066-57600). Trap blade 186, flame trap 187,
                    * Magical Harp 434, Ancient Doom 565, Solar Eruption
                    * pillar 607: none either (57066-57600). Moon Lord's Eye
                    * 490: no owner-block arm. */
                   && proj->type != 567 && proj->type != 568
                   && proj->type != 186 && proj->type != 187
                   && proj->type != 434 && proj->type != 565 && proj->type != 607
                   /* Portal 490: no owner-block arm (57066-57600). */
                   && proj->type != 490
                   /* DD2 Ballista bolt 680: no owner-block arm either. */
                   && proj->type != 680) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Kill owner drop type=%d Projectile.cs 57066",
                                    (int)proj->type);
        } else if (tr_projectile_style147_supported_type(proj->type)
                   && (proj->type == 716 || proj->type == 718)) {
            rc = tr_projectile_kill_explode_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->owner == sim->world.my_player && proj->bobber) {
        /* Projectile.cs 51702-51715. PopupText.ClearSonarText is a no-op
         * when sonarText < 0 or the slot is not sonar. GiveItem stays
         * fail-closed; this lane's kill fixture has ai[1] == 0. */
        if (proj->local_ai[2] >= 1.0f) {
            /* Projectile.cs 51705-51710. PopupText is schema-skipped. */
        }
        /* GiveItem already ran in tr_player_fishing_bobber_kill. */
        proj->ai[1] = 0.0f;
    }
    proj->active = 0;
    return TR_TICK_OK;
}

static int cut_ignore(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t t)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* Player.GetTileCutIgnorance. Player.cs 37202-37211. */
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tile_sets_tile_cut_ignore_none(t);
    pl = &sim->players[owner];
    if (!proj->trap && pl->dont_hurt_nature)
        return tr_tile_sets_tile_cut_ignore_ignore_dont_hurt_nature(t);
    return tr_tile_sets_tile_cut_ignore_none(t);
}

static int can_cut_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t below;
    uint16_t t;

    /* WorldGen.CanCutTile. WorldGen.cs 65105-65115. */
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y + 1))
        return 0;
    below = tile_type_at(w, x, y + 1);
    if (below == 78 || below == 380 || below == 579)
        return 0;
    t = tile_type_at(w, x, y);
    if (t == 254)
        return tile_frame_x_at(w, x, y) >= 144;
    return 1;
}

static int cut_neighborhood(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            int want_484, int want_cracked, int32_t line)
{
    const tr_world_t *w;
    int32_t num9, num10, num11, num12, i, j;

    /* Projectile.cs 14132-14157 and 14161-14186. */
    (void)line;
    w = &sim->ck->world;
    num9 = tr_f32_to_i32(proj->position.x + proj->velocity.x - 1.0f) / 16;
    num10 = tr_f32_to_i32((proj->position.x + (float)proj->width
                           + proj->velocity.x + 1.0f) / 16.0f)
        + 1;
    num11 = tr_f32_to_i32(proj->position.y + proj->velocity.y - 1.0f) / 16;
    num12 = tr_f32_to_i32((proj->position.y + (float)proj->height
                           + proj->velocity.y + 1.0f) / 16.0f)
        + 1;
    if (num9 < 0)
        num9 = 0;
    if (num10 > sim->world.max_tiles_x)
        num10 = sim->world.max_tiles_x;
    if (num11 < 0)
        num11 = 0;
    if (num12 > sim->world.max_tiles_y)
        num12 = sim->world.max_tiles_y;
    for (i = num9; i < num10; i++) {
        for (j = num11; j < num12; j++) {
            uint16_t t;
            if (!tile_in_world(w, i, j))
                continue;
            t = tile_type_at(w, i, j);
            if (cut_ignore(sim, proj, (int32_t)t))
                continue;
            if (want_484 && t == 484 && can_cut_tile(sim, i, j)) {
                int krc = tr_projectile_tiles_kill_cut(sim, i, j);
                if (krc != TR_TICK_OK)
                    return krc;
            }
            if (want_cracked && tr_tile_sets_cracked_bricks((int32_t)t)
                && can_cut_tile(sim, i, j)) {
                int krc = tr_projectile_tiles_kill_cut(sim, i, j);
                if (krc != TR_TICK_OK)
                    return krc;
            }
        }
    }
    return TR_TICK_OK;
}

static int cut_tile_id(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       int32_t type, int32_t line)
{
    (void)type;
    return cut_neighborhood(sim, proj, 1, 0, line);
}

static int cut_cracked_bricks(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return cut_neighborhood(sim, proj, 0, 1, 14160);
}

static int cut_tiles_at(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        tr_tick_vec2_t box, int32_t box_w, int32_t box_h)
{
    const tr_world_t *w;
    int32_t num, num2, num3, num4, i, j;

    /* Projectile.CutTilesAt. Projectile.cs 12107-12138. */
    w = &sim->ck->world;
    num = tr_f32_to_i32(box.x / 16.0f);
    num2 = tr_f32_to_i32((box.x + (float)box_w) / 16.0f) + 1;
    num3 = tr_f32_to_i32(box.y / 16.0f);
    num4 = tr_f32_to_i32((box.y + (float)box_h) / 16.0f) + 1;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            uint16_t t;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            t = tile_type_at(w, i, j);
            if (t >= 699 || !sim->world.tile_cut[t])
                continue;
            if (cut_ignore(sim, proj, (int32_t)t))
                continue;
            if (!can_cut_tile(sim, i, j))
                continue;
            {
                int krc = tr_projectile_tiles_kill_cut(sim, i, j);
                if (krc != TR_TICK_OK)
                    return krc;
            }
        }
    }
    return TR_TICK_OK;
}

static int can_cut_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.CanCutTiles. Projectile.cs 12140-12148. */
    (void)sim;
    if (proj->ai_style == 45 || proj->ai_style == 137 || proj->ai_style == 92
        || proj->ai_style == 105 || proj->ai_style == 106)
        return 0;
    if (!proj_type_ok(proj->type))
        return 0;
    if (tr_proj_sets_is_agolf_ball(proj->type))
        return 0;
    if (proj->type == 463 || proj->type == 69 || proj->type == 70
        || proj->type == 621 || proj->type == 10 || proj->type == 11
        || proj->type == 379 || proj->type == 407 || proj->type == 476
        || proj->type == 623 || proj->type == 833 || proj->type == 834
        || proj->type == 835 || proj->type == 818 || proj->type == 831
        || proj->type == 820 || proj->type == 864 || proj->type == 970
        || proj->type == 995 || proj->type == 908)
        return 0;
    if (proj->type >= 625 && proj->type <= 628)
        return 0;
    return proj->type != 1020;
}

static void swap_i32(int32_t *a, int32_t *b)
{
    int32_t t = *a;
    *a = *b;
    *b = t;
}

static int32_t abs_i32(int32_t x)
{
    if (x >= 0)
        return x;
    return (int32_t)(0u - (uint32_t)x);
}

static int to_tile_coord_d(double v)
{
    /* Vector2D.ToTileCoordinates. Utils.cs 1036. */
    return tr_f64_to_i32(v) >> 4;
}

static int plot_line_fn(tr_tick_sim_t *sim, tr_tile_plot_fn fn, void *ctx, int32_t x0,
                        int32_t y0, int32_t x1, int32_t y1, int jump)
{
    /* Utils.PlotLine. Utils.cs 1260-1304. 1 continue, 0 stop, <0 error. */
    int flag;
    int32_t num, num2, num3, num4, num5, num6, i;
    int pr;

    if (x0 == x1 && y0 == y1)
        return fn(sim, ctx, x0, y0);
    flag = abs_i32(y1 - y0) > abs_i32(x1 - x0);
    if (flag) {
        swap_i32(&x0, &y0);
        swap_i32(&x1, &y1);
    }
    num = abs_i32(x1 - x0);
    num2 = abs_i32(y1 - y0);
    num3 = num / 2;
    num4 = y0;
    num5 = (x0 < x1) ? 1 : -1;
    num6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += num5) {
        pr = flag ? fn(sim, ctx, num4, i) : fn(sim, ctx, i, num4);
        if (pr <= 0)
            return pr;
        num3 -= num2;
        if (num3 >= 0)
            continue;
        num4 += num6;
        if (!jump) {
            pr = flag ? fn(sim, ctx, num4, i) : fn(sim, ctx, i, num4);
            if (pr <= 0)
                return pr;
        }
        num3 += num;
    }
    return 1;
}

int tr_plot_tile_line(tr_tick_sim_t *sim, double sx, double sy, double ex, double ey,
                      double width, tr_tile_plot_fn fn, void *ctx)
{
    /* Utils.PlotTileLine. Utils.cs 1334-1347: the outer PlotLine (jump)
     * walks start..end tiles, each running an inner PlotLine (no jump)
     * across the perpendicular offsets. 1 done, 0 stopped, <0 error. */
    double num = width / 2.0;
    double dx = ex - sx, dy = ey - sy;
    double len = sqrt(dx * dx + dy * dy);
    int32_t minx, miny, maxx, maxy, x0, y0, x1, y1, n, n2, n3, n4, n5, n6, i;
    int flag;
    int pr;

    x0 = to_tile_coord_d(sx);
    y0 = to_tile_coord_d(sy);
    x1 = to_tile_coord_d(ex);
    y1 = to_tile_coord_d(ey);
    {
        /* ReLogic Vector2D / double multiplies by 1.0 / divider. A zero-length
         * line gives NaN offsets; (int)NaN is INT32_MIN on the x86-64 oracle
         * (numeric.h), so the perpendicular points land far out of the
         * world and the first plot stops the walk. */
        double ux = dx * (1.0 / len), uy = dy * (1.0 / len);
        double px = (0.0 - uy) * num, py = ux * num;

        minx = to_tile_coord_d(sx - px) - x0;
        miny = to_tile_coord_d(sy - py) - y0;
        maxx = to_tile_coord_d(sx + px) - x0;
        maxy = to_tile_coord_d(sy + py) - y0;
    }
    if (x0 == x1 && y0 == y1)
        return plot_line_fn(sim, fn, ctx, x0 + minx, y0 + miny, x0 + maxx, y0 + maxy, 0);
    flag = abs_i32(y1 - y0) > abs_i32(x1 - x0);
    if (flag) {
        swap_i32(&x0, &y0);
        swap_i32(&x1, &y1);
    }
    n = abs_i32(x1 - x0);
    n2 = abs_i32(y1 - y0);
    n3 = n / 2;
    n4 = y0;
    n5 = (x0 < x1) ? 1 : -1;
    n6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += n5) {
        int32_t qx = flag ? n4 : i, qy = flag ? i : n4;

        pr = plot_line_fn(sim, fn, ctx, qx + minx, qy + miny, qx + maxx, qy + maxy, 0);
        if (pr <= 0)
            return pr;
        n3 -= n2;
        if (n3 >= 0)
            continue;
        n4 += n6;
        n3 += n;
    }
    return 1;
}

typedef struct {
    float r, g, b;
    int open;
    int rc;
} cast_light_ctx_t;

static int cast_light_plot(tr_tick_sim_t *sim, void *vctx, int32_t x, int32_t y)
{
    /* DelegateMethods.CastLight / CastLightOpen. DelegateMethods.cs 508-530. */
    cast_light_ctx_t *c = (cast_light_ctx_t *)vctx;
    const tr_world_t *w = &sim->ck->world;

    if (x < 0 || x >= sim->world.max_tiles_x || y < 0 || y >= sim->world.max_tiles_y)
        return 0;
    if (c->open) {
        size_t id = tr_tile_id(w, x, y);
        uint32_t bits = w->state[id].bits;
        int32_t t = (int32_t)w->tile_type[id];

        if (!((bits & TR_STATE_ACTIVE) == 0 || (bits & TR_STATE_ACTUATED) != 0
              || (t < 699 && sim->world.tile_solid_top[t])
              || !(t < 699 && sim->world.tile_solid[t])))
            return 1;
    }
    c->rc = tr_light_add(sim, x, y, c->r, c->g, c->b);
    return c->rc == TR_TICK_OK ? 1 : -1;
}

int tr_cast_light_entity(tr_tick_sim_t *sim, float px, float py, int32_t w, int32_t h, float vx,
                         float vy, float vel_mul, float w_line, float w_lr, float r, float g,
                         float b)
{
    /* PlotTileLine(Center, Center + velocity * vel_mul, w_line, CastLightOpen)
     * then PlotTileLine(Left, Right, w_lr, CastLightOpen). Entity.Center /
     * Left / Right use int halves (Entity.cs). */
    float cx = px + (float)(w / 2), cy = py + (float)(h / 2);
    int rc = tr_cast_light_line(sim, cx, cy, cx + vx * vel_mul, cy + vy * vel_mul, w_line, r, g,
                                b, 1);

    if (rc != TR_TICK_OK)
        return rc;
    return tr_cast_light_line(sim, px, cy, px + (float)w, cy, w_lr, r, g, b, 1);
}

int tr_cast_light_point(tr_tick_sim_t *sim, int32_t x, int32_t y, float r, float g, float b,
                        int open)
{
    /* A direct DelegateMethods.CastLight[Open](x, y) call. */
    cast_light_ctx_t c;

    c.r = r;
    c.g = g;
    c.b = b;
    c.open = open;
    c.rc = TR_TICK_OK;
    return cast_light_plot(sim, &c, x, y) < 0 ? c.rc : TR_TICK_OK;
}

int tr_cast_light_line(tr_tick_sim_t *sim, float sx, float sy, float ex, float ey, float width,
                       float r, float g, float b, int open)
{
    /* Utils.PlotTileLine(start, end, width, DelegateMethods.CastLight[Open])
     * with DelegateMethods.v3_1 = (r, g, b). Vector2 -> Vector2D widens. */
    cast_light_ctx_t c;
    int pr;

    c.r = r;
    c.g = g;
    c.b = b;
    c.open = open;
    c.rc = TR_TICK_OK;
    pr = tr_plot_tile_line(sim, (double)sx, (double)sy, (double)ex, (double)ey, (double)width,
                           cast_light_plot, &c);
    if (pr < 0)
        return c.rc;
    return TR_TICK_OK;
}

static int plot_cut_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        int32_t x, int32_t y)
{
    /* DelegateMethods.CutTiles. DelegateMethods.cs 630-650.
     * Returns 1 continue, 0 stop PlotLine, -1 would KillTile. */
    const tr_world_t *w;
    uint16_t t;

    if (x < 1 || y < 1 || x >= sim->world.max_tiles_x - 1
        || y >= sim->world.max_tiles_y - 1)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    t = tile_type_at(w, x, y);
    if (t >= 699 || !sim->world.tile_cut[t])
        return 1;
    if (cut_ignore(sim, proj, (int32_t)t))
        return 1;
    if (!can_cut_tile(sim, x, y))
        return 1;
    {
        int krc = tr_projectile_tiles_kill_cut(sim, x, y);
        if (krc != TR_TICK_OK)
            return -1;
    }
    return 1;
}

static int plot_line_cut(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                         int jump)
{
    /* Utils.PlotLine. Utils.cs 1260-1304. */
    int flag;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;
    int pr;

    if (x0 == x1 && y0 == y1)
        return plot_cut_one(sim, proj, x0, y0);

    flag = abs_i32(y1 - y0) > abs_i32(x1 - x0);
    if (flag) {
        swap_i32(&x0, &y0);
        swap_i32(&x1, &y1);
    }
    num = abs_i32(x1 - x0);
    num2 = abs_i32(y1 - y0);
    num3 = num / 2;
    num4 = y0;
    num5 = (x0 < x1) ? 1 : -1;
    num6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += num5) {
        if (flag)
            pr = plot_cut_one(sim, proj, num4, i);
        else
            pr = plot_cut_one(sim, proj, i, num4);
        if (pr <= 0)
            return pr;
        num3 -= num2;
        if (num3 >= 0)
            continue;
        num4 += num6;
        if (!jump) {
            if (flag)
                pr = plot_cut_one(sim, proj, num4, i);
            else
                pr = plot_cut_one(sim, proj, i, num4);
            if (pr <= 0)
                return pr;
        }
        num3 += num;
    }
    return 1;
}

static int plot_tile_line_seg(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              double sx, double sy, double ex, double ey,
                              double width)
{
    /* Utils.PlotTileLine. Utils.cs 1334-1347. */
    double num;
    double dx;
    double dy;
    double len;
    double ux;
    double uy;
    double px;
    double py;
    int32_t p0x;
    int32_t p0y;
    int32_t p1x;
    int32_t p1y;
    int32_t p2x;
    int32_t p2y;
    int32_t p3x;
    int32_t p3y;
    int32_t minx;
    int32_t miny;
    int32_t maxx;
    int32_t maxy;
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
    int flag;
    int32_t n;
    int32_t n2;
    int32_t n3;
    int32_t n4;
    int32_t n5;
    int32_t n6;
    int32_t i;
    int pr;

    num = width / 2.0;
    dx = ex - sx;
    dy = ey - sy;
    len = sqrt(dx * dx + dy * dy);
    if (!(len > 0.0) || len != len) {
        /* Utils.cs 1338: 0/0 is NaN; ToTileCoordinates(NaN) is 0. */
        p0x = 0;
        p0y = 0;
        p1x = 0;
        p1y = 0;
        p2x = to_tile_coord_d(sx);
        p2y = to_tile_coord_d(sy);
        p3x = to_tile_coord_d(ex);
        p3y = to_tile_coord_d(ey);
        minx = p0x - p2x;
        miny = p0y - p2y;
        maxx = p1x - p2x;
        maxy = p1y - p2y;
        x0 = p2x;
        y0 = p2y;
        x1 = p3x;
        y1 = p3y;
        pr = plot_line_cut(sim, proj, x0 + minx, y0 + miny, x0 + maxx,
                           y0 + maxy, 0);
        if (pr < 0)
            return TR_TICK_ERR_UNIMPLEMENTED;
        return TR_TICK_OK;
    }
    /* ReLogic Vector2D / double multiplies by 1.0 / divider. */
    ux = dx * (1.0 / len);
    uy = dy * (1.0 / len);
    px = (0.0 - uy) * num;
    py = ux * num;
    p0x = to_tile_coord_d(sx - px);
    p0y = to_tile_coord_d(sy - py);
    p1x = to_tile_coord_d(sx + px);
    p1y = to_tile_coord_d(sy + py);
    p2x = to_tile_coord_d(sx);
    p2y = to_tile_coord_d(sy);
    p3x = to_tile_coord_d(ex);
    p3y = to_tile_coord_d(ey);
    minx = p0x - p2x;
    miny = p0y - p2y;
    maxx = p1x - p2x;
    maxy = p1y - p2y;

    x0 = p2x;
    y0 = p2y;
    x1 = p3x;
    y1 = p3y;
    if (x0 == x1 && y0 == y1) {
        pr = plot_line_cut(sim, proj, x0 + minx, y0 + miny, x0 + maxx,
                           y0 + maxy, 0);
        if (pr < 0)
            return TR_TICK_ERR_UNIMPLEMENTED;
        return TR_TICK_OK;
    }
    flag = abs_i32(y1 - y0) > abs_i32(x1 - x0);
    if (flag) {
        swap_i32(&x0, &y0);
        swap_i32(&x1, &y1);
    }
    n = abs_i32(x1 - x0);
    n2 = abs_i32(y1 - y0);
    n3 = n / 2;
    n4 = y0;
    n5 = (x0 < x1) ? 1 : -1;
    n6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += n5) {
        int32_t px0;
        int32_t py0;
        if (flag) {
            px0 = n4;
            py0 = i;
        } else {
            px0 = i;
            py0 = n4;
        }
        pr = plot_line_cut(sim, proj, px0 + minx, py0 + miny, px0 + maxx,
                           py0 + maxy, 0);
        if (pr < 0)
            return TR_TICK_ERR_UNIMPLEMENTED;
        if (pr == 0)
            return TR_TICK_OK;
        n3 -= n2;
        if (n3 >= 0)
            continue;
        n4 += n6;
        n3 += n;
    }
    return TR_TICK_OK;
}

static int plot_tile_line_cut(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Utils.PlotTileLine along Center -> Center + velocity * localAI[1].
     * Projectile.cs 12057. Width is (float)width * scale. */
    double sx;
    double sy;
    double ex;
    double ey;
    double width;

    sx = (double)(proj->position.x + (float)proj->width * 0.5f);
    sy = (double)(proj->position.y + (float)proj->height * 0.5f);
    ex = sx + (double)(proj->velocity.x * proj->local_ai[1]);
    ey = sy + (double)(proj->velocity.y * proj->local_ai[1]);
    width = (double)((float)proj->width * proj->scale);
    return plot_tile_line_seg(sim, proj, sx, sy, ex, ey, width);
}

static int cut_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t box;
    int rc;

    /* Projectile.CutTiles. Projectile.cs 12046-12105. */
    if (!can_cut_tiles(sim, proj))
        return TR_TICK_OK;
    if (proj->type == 461 || proj->type == 632 || proj->type == 642) {
        rc = plot_tile_line_cut(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj_type_ok(proj->type) && tr_proj_sets_is_awhip(proj->type)) {
        /* Projectile.cs 12060-12067. flag stays false, skip CutTilesAt. */
        tr_tick_vec2_t pts[64];
        int32_t n;
        int32_t i;
        float half_w;
        float line_w;

        n = 0;
        rc = tr_projectile_style165_fill_whip_control_points(sim, proj, pts,
                                                             64, &n);
        if (rc != TR_TICK_OK)
            return rc;
        half_w = (float)proj->width * proj->scale / 2.0f;
        line_w = (float)proj->height * proj->scale;
        for (i = 0; i < n; i++) {
            rc = plot_tile_line_seg(sim, proj,
                                    (double)(pts[i].x - half_w),
                                    (double)pts[i].y,
                                    (double)(pts[i].x + half_w),
                                    (double)pts[i].y,
                                    (double)line_w);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 611) {
        /* Projectile.cs 12079-12081; flag stays true, CutTilesAt follows. */
        float vx = proj->velocity.x, vy = proj->velocity.y, ux = 0.0f, uy = 0.0f;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        if (!((vx == 0.0f && vy == 0.0f) || vx != vx || vy != vy)) {
            float len = (float)sqrt((double)(vx * vx + vy * vy));

            ux = vx * (1.0f / len);
            uy = vy * (1.0f / len);
        }
        rc = plot_tile_line_seg(sim, proj, (double)cx, (double)cy,
                                (double)(cx + vx + ux * 48.0f), (double)(cy + vy + uy * 48.0f),
                                (double)((float)proj->width * proj->scale));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 756 || proj->type == 927) {
        /* Projectile.cs 12070-12077 (756: SafeNormalize(-UnitY), 200, 22;
         * 927: SafeNormalize(UnitX), 220, 80). flag stays true, CutTilesAt follows. */
        int is927 = proj->type == 927;
        float vx = proj->velocity.x, vy = proj->velocity.y;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float len = (float)sqrt((double)(vx * vx + vy * vy));

        if ((vx == 0.0f && vy == 0.0f) || vx != vx || vy != vy) {
            vx = is927 ? 1.0f : 0.0f;
            vy = is927 ? 0.0f : -1.0f;
        } else {
            vx *= 1.0f / len;
            vy *= 1.0f / len;
        }
        rc = plot_tile_line_seg(sim, proj, (double)cx, (double)cy,
                                (double)(cx + vx * (is927 ? 220.0f : 200.0f) * proj->scale),
                                (double)(cy + vy * (is927 ? 220.0f : 200.0f) * proj->scale),
                                (double)((is927 ? 80.0f : 22.0f) * proj->scale));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 697 || proj->type == 707) {
        /* Projectile.cs 12082-12088; flag stays true, CutTilesAt follows. */
        float num = proj->type == 707 ? 60.0f : 40.0f;
        float sg = proj->velocity.x > 0.0f ? 1.0f : proj->velocity.x < 0.0f ? -1.0f : 0.0f;
        float f = proj->rotation - 3.14159274f / 4.0f * sg;
        float ux = (float)cos((double)f), uy = (float)sin((double)f);
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        rc = plot_tile_line_seg(sim, proj, (double)(cx + ux * (0.0f - num)),
                                (double)(cy + uy * (0.0f - num)), (double)(cx + ux * num),
                                (double)(cy + uy * num), (double)((float)proj->width * proj->scale));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->ai_style == 19) {
        /* Spear extension box. Projectile.cs 12097-12099; flag stays true. */
        int32_t ex, ey, ew, eh;

        if (tr_projectile_spear_extension_hitbox(sim, proj, &ex, &ey, &ew, &eh)) {
            tr_tick_vec2_t ebox;

            ebox.x = (float)ex;
            ebox.y = (float)ey;
            rc = cut_tiles_at(sim, proj, ebox, ew, eh);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->ai_style == 190 || proj->ai_style == 191) {
        /* Swing arc. Projectile.cs 12092-12098; flag false, no CutTilesAt. */
        float q = (float)3.14159265358979323846 / 4.0f;
        float a2 = proj->rotation - q, a3 = proj->rotation + q;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float v2x = (float)cos((double)a2) * 60.0f * proj->scale;
        float v2y = (float)sin((double)a2) * 60.0f * proj->scale;
        float v3x = (float)cos((double)a3) * 60.0f * proj->scale;
        float v3y = (float)sin((double)a3) * 60.0f * proj->scale;
        float num2 = 60.0f * proj->scale;

        return plot_tile_line_seg(sim, proj, (double)(cx + v2x), (double)(cy + v2y),
                                  (double)(cx + v3x), (double)(cy + v3y), (double)num2);
    }
    if (tr_projectile_style161_supported_type(proj->type)) {
        /* Projectile.cs 12076. tape-e3 copper shortsword 938. The line end
         * is Center + dir * 10 (unscaled); flag stays true, so CutTilesAt
         * still runs after it (Projectile.cs 12101). */
        float vx = proj->velocity.x;
        float vy = proj->velocity.y;
        float len;
        float scale;
        float cx;
        float cy;
        /* FNA Vector2.Length: float squares, double sqrt. */
        len = (float)sqrt((double)(vx * vx + vy * vy));
        if (len == 0.0f) {
            vx = 0.0f;
            vy = -1.0f;
        } else {
            /* FNA Vector2.Normalize multiplies by 1 / Length. */
            vx *= 1.0f / len;
            vy *= 1.0f / len;
        }
        scale = proj->scale;
        if (scale == 0.0f)
            scale = 1.0f;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        rc = plot_tile_line_seg(sim, proj, (double)cx, (double)cy,
                                (double)(cx + vx * 10.0f),
                                (double)(cy + vy * 10.0f),
                                (double)(10.0f * scale));
        if (rc != TR_TICK_OK)
            return rc;
    }
    box = proj->position;
    return cut_tiles_at(sim, proj, box, proj->width, proj->height);
}

static int bombs_hurt_players(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t j;
    int32_t px, py;

    /* Projectile.BombsHurtPlayers. Projectile.cs 11901-11937.
     * Damage() always calls this for friendly owner projectiles; the
     * aiStyle/timeLeft guard is inside the body. */
    if (!(proj->ai_style == 16
          || (proj_type_ok(proj->type) && tr_proj_sets_explosive(proj->type))))
        return TR_TICK_OK;
    if (proj_type_ok(proj->type) && tr_proj_sets_rockets_skip_damage_for_players(proj->type))
        return TR_TICK_OK;
    if (proj->time_left > 1 && proj->type != 108 && proj->type != 164
        && proj->type != 1002)
        return TR_TICK_OK;
    j = proj->owner;
    if (j < 0 || j >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    pl = &sim->players[j];
    if (!pl->active || pl->dead || pl->immune)
        return TR_TICK_OK;
    if (proj->owner_hit_check) {
        tr_tick_player_t *owner_pl;
        int32_t owner;
        owner = proj->owner;
        if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
            return TR_TICK_OK;
        owner_pl = &sim->players[owner];
        if (!can_hit_melee_player(sim, proj, owner_pl, pl))
            return TR_TICK_OK;
    }
    px = tr_f32_to_i32(pl->position.x);
    py = tr_f32_to_i32(pl->position.y);
    if (!rect_intersects(tr_f32_to_i32(proj->position.x), tr_f32_to_i32(proj->position.y),
                  proj->width, proj->height, px, py, pl->width, pl->height))
        return TR_TICK_OK;
    {
        double hurt;
        int32_t num;
        int dodgeable;
        int rc;
        if (pl->position.x + (float)(pl->width / 2)
            < proj->position.x + (float)(proj->width / 2))
            proj->direction = -1;
        else
            proj->direction = 1;
        num = tr_main_damage_var(sim, (float)proj->damage, 0.0f - pl->luck,
                                 11915u);
        dodgeable = proj_is_damage_dodgable(proj);
        /* pvp unless 108/1002. Projectile.cs 11917-11921. */
        tr_player_hurt_set_pvp(proj->type != 108 && proj->type != 1002);
        /* playerIndex. Projectile.cs 11915-11924. */
        if (proj->type >= 0 && proj->type < TR_PROJ_SETS_COUNT
            && tr_proj_sets_is_agravestone(proj->type))
            tr_player_hurt_set_death_player((int32_t)proj->ai[0]);
        else
            tr_player_hurt_set_death_player(proj->type != 108 && proj->type != 1002
                                            ? proj->owner : -1);
        rc = tr_player_hurt_from_projectile(sim, pl, proj, num,
                                            proj->direction, -1, dodgeable,
                                            &hurt);
        tr_player_hurt_set_pvp(0);
        if (rc != TR_TICK_OK)
            return rc;
        if (hurt > 0.0 && !pl->dead) {
            /* Projectile.StatusPlayer. Projectile.cs 9978-10184. Types with
             * no arm (28/29/37/108, 133-144, explosives) fall through and
             * consume no RNG. */
            rc = tr_projectile_status_player(sim, pl, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->trap) {
            /* Projectile.cs 11931-11936. HandleSpecialEvent is achievement
             * state, same fail-closed as the Damage hostile arm. */
            pl->trap_debuff_source = 1;
            if (pl->dead)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented trap AchievementsHelper Projectile.cs 11934");
        }
        return TR_TICK_OK;
    }
}

/* The vanillaCanDamage = false list. Projectile.cs 10188 (critters lane:
 * the whole condition; the early returns below predate it). Returns 1 when
 * Damage returns at once, -1 on a fail-closed clause. */
static int vanilla_cannot_damage(const tr_tick_projectile_t *proj)
{
    int32_t t = proj->type, a = proj->ai_style;
    float ai0 = proj->ai[0], ai1 = proj->ai[1], l0 = proj->local_ai[0], l1 = proj->local_ai[1];
    if (t == 18 || t == 72 || t == 86 || t == 87 || a == 31 || a == 32 || t == 226 || t == 378
        || t == 613 || t == 650 || t == 882 || t == 888 || t == 895 || t == 896
        || (t == 434 && l0 != 0.0f) || t == 439 || t == 444)
        return 1;
    if (t == 451 && ai0 != 0.0f) {
        if (proj->penetrate == 0)
            return -1;
        if ((int32_t)(ai0 - 1.0f) / proj->penetrate == 0 || ai1 < 5.0f)
            return 1;
    }
    if (t == 500 || t == 653 || t == 1018 || t == 460 || t == 633 || t == 600 || t == 601
        || t == 602 || t == 535 || (t == 631 && l1 == 0.0f) || (t == 537 && l0 <= 30.0f)
        || t == 651 || (t == 188 && l0 < 5.0f) || (a == 137 && ai0 != 0.0f) || a == 138
        || (t == 261 && (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                             + proj->velocity.y * proj->velocity.y)) < 1.5f)
        || (t == 818 && ai0 < 1.0f) || t == 831 || t == 970
        || ((t == 833 || t == 834 || t == 835) && ai0 == 4.0f) || (t == 281 && ai0 == -3.0f)
        || ((t == 598 || t == 636 || t == 614 || t == 971 || t == 975) && ai0 == 1.0f)
        || (t == 923 && l0 <= 60.0f) || (t == 919 && l0 <= 60.0f)
        || (a == 15 && ai0 == 0.0f && l1 <= 12.0f) || t == 861
        || (t >= 511 && t <= 513 && ai1 >= 1.0f) || t == 1007
        || (a == 93 && ai0 != 0.0f && ai0 != 2.0f) || (a == 10 && l1 == -1.0f)
        || (t == 85 && l0 >= 54.0f))
        return 1;
    if (proj_type_ok(t) && tr_proj_sets_main_proj_pet(t) && t != 266 && t != 407 && t != 317
        && (t != 388 || ai0 != 2.0f) && (t < 390 || t > 392) && (t < 393 || t > 395)
        && (t != 533 || !(ai0 >= 6.0f) || !(ai0 <= 8.0f)) && (t < 625 || t > 628)
        && (t != 755 || ai0 == 0.0f) && (t != 946 || ai0 == 0.0f) && t != 758 && t != 951
        && t != 963 && t != 833 && t != 834 && t != 835 && t != 864
        && (t != 623 || ai0 != 2.0f)
        && (t != 759 || proj->frame == tr_proj_sets_main_proj_frames(759) - 1)) {
        return 1;
    }
    return 0;
}

static int projectile_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int cd = vanilla_cannot_damage(proj);

    if (cd < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage vanillaCanDamage type=%d Projectile.cs 10188",
                                (int)proj->type);
    if (cd > 0)
        return TR_TICK_OK;

    /* Projectile.Damage. Projectile.cs 10185-11720. Types 1 and 14 are not
     * in the vanillaCanDamage=false list. Type 188 is while localAI[0] < 5.
     * Types 18/72/86/87 (aiStyle 11 light pets) are in the skip list.
     * Projectile.cs 10188. */
    if (tr_projectile_style11_supported_type(proj->type))
        return TR_TICK_OK;
    if (proj->type == 444)
        return TR_TICK_OK;
    if (proj->type == 188 && proj->local_ai[0] < 5.0f)
        return TR_TICK_OK;
    if (proj->type == 919 && proj->local_ai[0] <= 60.0f)
        return TR_TICK_OK;
    if (proj->type == 85 && proj->local_ai[0] >= 54.0f)
        return TR_TICK_OK;
    if (tr_projectile_style124_supported_type(proj->type))
        return TR_TICK_OK;
    if (tr_projectile_style174_supported_type(proj->type))
        return TR_TICK_OK;
    if (proj->ai_style == 32)
        return TR_TICK_OK;
    if (tr_projectile_style42_supported_type(proj->type))
        return TR_TICK_OK;
    if (proj->ai_style == 93 && proj->ai[0] != 0.0f && proj->ai[0] != 2.0f)
        return TR_TICK_OK;
    if (tr_projectile_style100_supported_type(proj->type))
        return TR_TICK_OK;
    /* Projectile.cs 10188. Stuck nail (ai[0] != 0 and != 2) cannot damage. */
    if (proj->ai_style == 137 && proj->ai[0] != 0.0f)
        return TR_TICK_OK;
    if (proj->ai_style == 138)
        return TR_TICK_OK;
    /* vanillaCanDamage=false when ai[0] != 0. Projectile.cs 10188. */
    /* vanillaCanDamage=false. Projectile.cs 10188. Type 460 is on that list;
     * type 615 is not and still runs CutTiles. */
    if (proj->type == 460)
        return TR_TICK_OK;
    /* vanillaCanDamage=false while ai[0] < 1. Projectile.cs 10188. */
    if (proj->type == 818 && proj->ai[0] < 1.0f)
        return TR_TICK_OK;
    if (proj->friendly && proj->owner == sim->world.my_player && !proj->npc_proj) {
        rc = bombs_hurt_players(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (!proj->minion) {
            rc = cut_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->owner == sim->world.my_player && proj->damage > 0) {
        /* Projectile.cs 10313-11724. NPC loop, StrikeNPC, immunity.
         * Death / checkDead is loot.c via combat.c. PvP is fail-closed
         * inside tr_npc_combat_projectile_damage_npcs. */
        rc = tr_npc_combat_projectile_damage_npcs(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Hostile player-hit arm. Projectile.cs 11767-11874. */
    return tr_projectile_damage_hostile(sim, proj);
}

int tr_projectile_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return projectile_damage(sim, proj);
}

static int apply_slope_sized(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             tr_vec2_t *vector2, int32_t num2, int32_t num3,
                             int *flag)
{
    tr_vec2_t vel;
    tr_vec4_t slope;
    tr_tick_vec2_t vector7;

    vel.x = proj->velocity.x;
    vel.y = proj->velocity.y;
    slope = tr_tick_slope_collision(sim, *vector2, vel, num2, num3,
                                    0.0f, 1);
    vector7.x = proj->position.x - vector2->x;
    vector7.y = proj->position.y - vector2->y;
    if (proj->ai_style == 137) {
        /* Projectile.cs 13933-13942. Y-only slope apply. */
        if (vector2->y != slope.y)
            *flag = 1;
        if (proj->velocity.y != slope.w)
            *flag = 1;
        vector2->y = slope.y;
        proj->position.y = vector2->y + vector7.y;
        proj->velocity.y = slope.w;
        return TR_TICK_OK;
    }
    if (vector2->x != slope.x)
        *flag = 1;
    if (vector2->y != slope.y)
        *flag = 1;
    if (proj->velocity.x != slope.z)
        *flag = 1;
    if (proj->velocity.y != slope.w)
        *flag = 1;
    vector2->x = slope.x;
    vector2->y = slope.y;
    proj->position.x = vector2->x + vector7.x;
    proj->position.y = vector2->y + vector7.y;
    proj->velocity.x = slope.z;
    proj->velocity.y = slope.w;
    return TR_TICK_OK;
}

static int switch_tiles_proj(tr_tick_sim_t *sim, tr_vec2_t pos, int32_t w,
                             int32_t h, tr_vec2_t old, int32_t obj)
{
    tr_tick_vec2_t p;
    tr_tick_vec2_t o;

    /* Projectile.cs 14038 / 15143 / 13370. Collision.SwitchTiles. */
    p.x = pos.x;
    p.y = pos.y;
    o.x = old.x;
    o.y = old.y;
    return tr_projectile_switch_tiles(sim, p, w, h, o, obj);
}

static int light_disc_bounce(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_vec2_t hit,
                             tr_tick_vec2_t normal)
{
    /* Projectile.LightDisc_Bounce. Projectile.cs 15147-15157. */
    tr_tick_vec2_t spinning;
    float dot;
    int bi;
    int rc;

    /* Vector2.Reflect does not normalize n. FNA Vector2.cs. */
    dot = proj->velocity.x * normal.x
        + proj->velocity.y * normal.y;
    spinning.x = proj->velocity.x - 2.0f * dot * normal.x;
    spinning.y = proj->velocity.y - 2.0f * dot * normal.y;
    for (bi = 0; bi < 4; bi++) {
        tr_tick_vec2_t bounce_vel;
        float dir;
        float mag;
        dir = rng_next_float(sim, 15151u) * 2.0f - 1.0f;
        mag = rng_next_float(sim, 15151u);
        bounce_vel = vec_rotated_by(spinning,
                             (double)((float)3.14159265358979323846
                                      / 4.0f * dir));
        /* (v * 0.6f) * NextFloat, left to right. */
        bounce_vel.x = bounce_vel.x * 0.6f * mag;
        bounce_vel.y = bounce_vel.y * 0.6f * mag;
        {
            /* Projectile.cs 15151-15156. */
            int32_t ds = 6000;
            int32_t d2 = 6000;
            float t;
            uint8_t cc[4];
            static const uint8_t c0[4] = { 219, 253, 0, 255 };
            static const uint8_t c1[4] = { 0, 255, 255, 255 };
            int k;

            rc = tr_npc_dust_new(sim, hit.x, hit.y, 0, 0, 306, 0.0f, 0.0f, 200,
                                 0, 0, 0, 0, 1.6f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", hit.x, hit.y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", bounce_vel.x,
                                          bounce_vel.y);
            if (rc != TR_TICK_OK)
                return rc;
            t = rng_next_float(sim, 15152u);
            for (k = 0; k < 4; k++) {
                int32_t n = (int32_t)((float)c0[k]
                                      + ((float)c1[k] - (float)c0[k]) * t);
                cc[k] = (uint8_t)(n < 0 ? 0 : n > 255 ? 255 : n);
            }
            rc = tr_npc_dust_set_color(sim, ds, "color", cc[0], cc[1], cc[2],
                                       cc[3]);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_clone(sim, ds, &d2);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, d2, "color", 255, 255, 255, 255);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, d2, "scale", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, d2, "alpha", 50);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_light_disc_bounce_hit(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* NPC hit: LightDisc_Bounce(Center + velocity.SafeNormalize(UnitX) * 8,
     * (-velocity).SafeNormalize(UnitX)). Projectile.cs 10815-10816. */
    tr_tick_vec2_t hit = entity_center(proj->position, proj->width, proj->height);
    tr_tick_vec2_t nrm = vec_safe_norm(proj->velocity);
    tr_tick_vec2_t neg, normal;

    if (nrm.x == 0.0f && nrm.y == 0.0f)
        nrm.x = 1.0f;
    hit.x += nrm.x * 8.0f;
    hit.y += nrm.y * 8.0f;
    neg.x = -proj->velocity.x;
    neg.y = -proj->velocity.y;
    normal = vec_safe_norm(neg);
    if (normal.x == 0.0f && normal.y == 0.0f)
        normal.x = 1.0f;
    return light_disc_bounce(sim, proj, hit, normal);
}

static int handle_movement(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_vec2_t wet_velocity)
{
    int flag = 0;
    int override_width = -1;
    int override_height = -1;
    float hitbox_frac_x = 0.5f;
    float hitbox_frac_y = 0.5f;
    int flag2 = 0;
    int flag4 = 0;
    int flag5 = 0;
    int flag6 = 1;
    int rc;
    tr_tick_vec2_t last_velocity;
    tr_vec2_t vector2;
    int32_t num2;
    int32_t num3;
    tr_vec2_t vel;
    tr_vec2_t clipped;

    /* Projectile.HandleMovement. Projectile.cs 13654-15145. */
    if (proj_type_ok(proj->type)
        && !tr_proj_sets_force_plate_detection_is_null(proj->type)) {
        if (!tr_proj_sets_force_plate_detection(proj->type))
            flag4 = 1;
        else
            flag5 = 1;
    }

    if (proj->tile_collide) {
        last_velocity = proj->velocity;
        if (proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type)) {
            /* Projectile.cs 13667-13671. Pets fall through platforms only
             * when the owner is below the pet. aiStyle 62 overwrites flag6
             * at 13685-13695 after this test. */
            tr_tick_player_t *pl;
            int32_t owner;
            flag6 = 0;
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement projPet owner Projectile.cs 13669");
            }
            pl = &sim->players[owner];
            if (pl->position.y + (float)pl->height - 12.0f
                > proj->position.y + (float)proj->height)
                flag6 = 1;
        }
        if (proj->type == 500 || proj->type == 653) {
            /* Projectile.cs 13673-13683. Platforms only when the owner is
             * below the shot. */
            tr_tick_player_t *pl;
            int32_t owner;
            flag6 = 0;
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement type Projectile.cs 13673");
            }
            pl = &sim->players[owner];
            if (pl->position.y + (float)pl->height
                > proj->position.y + (float)proj->height + 4.0f)
                flag6 = 1;
        }
        if (proj->type == 668) {
            /* Projectile.cs 13679-13683. Platforms only when the owner is
             * below the shot. */
            tr_tick_player_t *pl;
            int32_t owner;
            flag6 = 0;
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement type 668 owner Projectile.cs 13681");
            }
            pl = &sim->players[owner];
            if (pl->position.y + (float)pl->height
                > proj->position.y + (float)proj->height + 4.0f)
                flag6 = 1;
        }
        if (proj->ai_style == 62 || proj->ai_style == 66 || proj->ai_style == 53)
            flag6 = (proj->ai_style != 53);
        if (proj->type == 317)
            flag6 = 1;
        if (proj->type == 9 || proj->type == 12 || proj->type == 15
            || proj->type == 13)
            flag6 = 0;
        if (proj->ai_style == 10 && proj_type_ok(proj->type)
            && tr_proj_sets_falling_block_does_not_fall_through_platforms(
                proj->type))
            flag6 = 0;
        if (proj->type == 24)
            flag6 = 0;
        if (proj->type == 1020) {
            /* Projectile.cs 13727-13730. WrapAngle then fall through when
             * the drone is inverted past +/- PI/2. */
            flag6 = tr_projectile_style195_fall_through_platforms(proj->rotation);
        }
        if (proj->type == 663 || proj->type == 665 || proj->type == 667)
            flag6 = 0;
        if (proj->type == 688 || proj->type == 689 || proj->type == 690)
            flag6 = 0;
        if (proj->type == 691 || proj->type == 692 || proj->type == 693)
            flag6 = 0;
        if (proj->decides_manual_fall_through)
            flag6 = proj->should_fall_through ? 1 : 0;

        /* Projectile.cs 13737-13764. Kite collide boxes and hitboxCenterFrac
         * (0.75, 0.75). Separate ifs, not the else-if chain at 13766. */
        if (proj->type == 771 || proj->type == 822 || proj->type == 823
            || proj->type == 843 || proj->type == 846 || proj->type == 845
            || proj->type == 852) {
            override_width = proj->width;
            override_height = 34;
            hitbox_frac_x = 0.75f;
            hitbox_frac_y = 0.75f;
        }
        if (proj->type == 969) {
            /* Projectile.cs 13743-13746. */
            override_width = 18;
            override_height = 32;
        }
        if (proj->type == 824 || proj->type == 839 || proj->type == 840
            || proj->type == 850 || proj->type == 853) {
            override_width = proj->width;
            override_height = 58;
            hitbox_frac_x = 0.75f;
            hitbox_frac_y = 0.75f;
        }
        if (proj->type == 826 || proj->type == 830 || proj->type == 838) {
            override_width = proj->width;
            override_height = 38;
            hitbox_frac_x = 0.75f;
            hitbox_frac_y = 0.75f;
        }
        if (proj->type == 828 || proj->type == 829 || proj->type == 827
            || proj->type == 844) {
            override_width = proj->width;
            override_height = 22;
            hitbox_frac_x = 0.75f;
            hitbox_frac_y = 0.75f;
        }

        /* Projectile.cs 13766-13836. Collision hitbox override. */
        if (proj->ai_style == 29 || proj->type == 28 || proj->ai_style == 49
            || proj->type == 906 || proj->type == 903 || proj->type == 904
            || proj->type == 910) {
            override_width = proj->width - 8;
            override_height = proj->height - 8;
        } else if (proj->ai_style == 27) {
            /* Projectile.cs 13815-13818. Beams use a 4x4 (16-12) collide box. */
            override_width = proj->width - 12;
            override_height = proj->height - 12;
        } else if (proj->type == 533 && proj->ai[0] >= 6.0f) {
            /* Projectile.cs 13819-13822. Deadly Sphere dashes collide 6 wider. */
            override_width = proj->width + 6;
            override_height = proj->height + 6;
        } else if (proj->type == 3 || proj->type == 250 || proj->type == 267 || proj->type == 297
                   || proj->type == 323 || proj->type == 711) {
            /* Projectile.cs 13770-13773. Shuriken, type 250 Rainbow Front,
             * and type 297 use a 6x6 collide box. */
            override_width = 6;
            override_height = 6;
        } else if (proj->type == 308) {
            /* Projectile.cs 13774-13777. Frost Hydra uses a 26-wide collide box. */
            override_width = 26;
            override_height = proj->height;
        } else if (proj->type == 663 || proj->type == 665 || proj->type == 667) {
            /* Projectile.cs 13778-13780. Flameburst towers use a 16-wide box. */
            override_width = 16;
            override_height = proj->height;
        } else if (proj->type == 688 || proj->type == 689 || proj->type == 690) {
            /* Projectile.cs 13782-13785. 16-wide box, hitboxCenterFrac (0.5, 1). */
            override_width = 16;
            override_height = proj->height;
        } else if (proj->type == 691 || proj->type == 692 || proj->type == 693) {
            /* Projectile.cs 13778-13781. Explosive trap uses a 16-wide collide box. */
            override_width = 16;
            override_height = proj->height;
        } else if (proj->type == 617) {
            /* Projectile.cs 13838-13841. */
            override_width = (int32_t)(20.0f * proj->scale);
            override_height = (int32_t)(20.0f * proj->scale);
        } else if (proj->type == 261 || proj->type == 277) {
            /* Projectile.cs 13791-13794. Boulder of Earth / Bouncy Boulder. */
            override_width = 26;
            override_height = 26;
        } else if (proj->type == 6 || proj->type == 19 || proj->type == 52
            || proj->type == 106 || proj->type == 113 || proj->type == 262
            || proj->type == 271 || proj->type == 272 || proj->type == 273
            || proj->type == 280 || proj->type == 288
            || proj->type == 301 || proj->type == 320 || proj->type == 333
            || proj->type == 335 || proj->type == 343
            || proj->type == 481 || proj->type == 523 || proj->type == 598
            || proj->type == 636
            || proj->type == 867 || proj->type == 971 || proj->type == 975
            || proj->type == 1000 || proj->type == 496
            /* The rest of the 13795 list (npc-combat lane: 491 Flying Knife). */
            || proj->type == 491 || proj->type == 270 || proj->type == 274
            || proj->type == 344 || proj->type == 497 || proj->type == 520
            || proj->type == 585 || proj->type == 599 || proj->type == 837
            || proj->type == 861) {
            /* Projectile.cs 13795-13836. Collision hitbox override. */
            override_width = 10;
            override_height = 10;
        } else if (proj->type == 182 || proj->type == 190 || proj->type == 33 || proj->type == 866
            || proj->type == 229 || proj->type == 237 || proj->type == 243) {
            /* Projectile.cs 13811. Type 229/237/243 use width-20 collide box. */
            override_width = proj->width - 20;
            override_height = proj->height - 20;
        } else if (proj->type == 902 || proj->type == 634 || proj->type == 635
                   || proj->type == 582) { /* Projectile.cs 13834 (582 critters lane) */
            override_width = 8;
            override_height = 8;
        } else if (proj->type == 669 || proj->type == 706) {
            /* Projectile.cs 13787-13789. Type 706 shares this 10x10 box. */
            override_width = 10;
            override_height = 10;
        } else if (proj->type == 304) {
            /* Projectile.cs 13842-13845. Vampire Knives use a 4x4 box. */
            override_width = 4;
            override_height = 4;
        } else if (proj->type == 514) {
            /* Projectile.cs 13799-13802. Nail uses a 4x4 collide box. */
            override_width = 4;
            override_height = 4;
        } else if (proj->type == 248 || proj->type == 247 || proj->type == 507
                   || proj->type == 508 || proj->type == 662 || proj->type == 680
                   || proj->type == 685 || proj->type == 757 || proj->type == 928) {
            /* Projectile.cs 13803-13806. Javelins and similar: width - 12. */
            override_width = proj->width - 12;
            override_height = proj->height - 12;
        } else if (proj->ai_style == 18 || proj->type == 254) {
            /* Projectile.cs 13807-13809. Type 274 is tileCollide=false. */
            override_width = proj->width - 36;
            override_height = proj->height - 36;
        } else if (proj->ai_style == 9) {
            /* Projectile.cs 13846-13848. Magic missiles use a 4x4 collide box. */
            override_width = 4;
            override_height = 4;
        } else if (proj->type == 677 || proj->type == 678 || proj->type == 679) {
            /* Projectile.cs 13778-13781. Ballista uses a 16-wide collide box. */
            override_width = 16;
            override_height = proj->height;
        } else if (proj->type == 931) {
            /* Projectile.cs 13850-13852. Nightglow uses a 4x4 collide box. */
            override_width = 4;
            override_height = 4;
        }

        num2 = (override_width != -1) ? override_width : proj->width;
        num3 = (override_height != -1) ? override_height : proj->height;
        /* hitboxCenterFrac default (0.5, 0.5); kites use (0.75, 0.75).
         * Projectile.cs 13855-13863. Type 3 uses a smaller box. */
        vector2.x = proj->position.x + (float)proj->width * 0.5f
            - (float)num2 * hitbox_frac_x;
        vector2.y = proj->position.y + (float)proj->height * 0.5f
            - (float)num3 * hitbox_frac_y;
        if (proj->type == 688 || proj->type == 689 || proj->type == 690) {
            /* Center - (num2, num3) * (0.5, 1). Projectile.cs 13785 / 13895. */
            vector2.x = proj->position.x + (float)(proj->width / 2)
                - (float)num2 * 0.5f;
            vector2.y = proj->position.y + (float)(proj->height / 2)
                - (float)num3;
        }

        if (((proj->type == 440 || proj->type == 449 || proj->type == 606)
             && proj->ai[1] == 1.0f)
            || (proj->type == 466 && proj->local_ai[1] == 1.0f)
            || (proj->type == 580 && proj->local_ai[1] > 0.0f)
            || (proj->type == 640 && proj->local_ai[1] > 0.0f)) {
            /* Projectile.cs 13860. Skip TileCollision. */
        } else if (proj->ai_style == 10) {
            /* Projectile.cs 13865-13869. Style 10 uses TileCollision only;
             * no SlopeCollision and no wet/stepped path. */
            vel.x = proj->velocity.x;
            vel.y = proj->velocity.y;
            clipped = tr_tick_tile_collision(sim, vector2, vel, num2,
                                             num3, flag6, flag6, 1);
            proj->velocity.x = clipped.x;
            proj->velocity.y = clipped.y;
            if (proj->type >= 411 && proj->type <= 414) {
                /* Collision.AnyCollisionWithSpecificTiles. Collision.cs 1939.
                 * TileID.Sets.Falling, evenActuated true. */
                tr_vec2_t result;
                tr_vec2_t vector;
                tr_vec2_t vector2p;
                tr_vec2_t vector3;
                const tr_world_t *w;
                int32_t ia, ib, ja, jb, i, j;
                int32_t num5, num6, num7, num8;
                w = &sim->ck->world;
                result.x = proj->velocity.x;
                result.y = proj->velocity.y;
                vector = result;
                vector2p.x = vector2.x + proj->velocity.x;
                vector2p.y = vector2.y + proj->velocity.y;
                vector3 = vector2;
                ia = tr_f32_to_i32(vector2.x / 16.0f) - 1;
                ib = tr_f32_to_i32((vector2.x + (float)num2) / 16.0f) + 2;
                ja = tr_f32_to_i32(vector2.y / 16.0f) - 1;
                jb = tr_f32_to_i32((vector2.y + (float)num3) / 16.0f) + 2;
                if (ia < 0)
                    ia = 0;
                if (ib > sim->world.max_tiles_x)
                    ib = sim->world.max_tiles_x;
                if (ja < 0)
                    ja = 0;
                if (jb > sim->world.max_tiles_y)
                    jb = sim->world.max_tiles_y;
                num5 = num6 = num7 = num8 = -1;
                for (i = ia; i < ib; i++) {
                    for (j = ja; j < jb; j++) {
                        uint16_t t;
                        float vx, vy;
                        int32_t num9;
                        if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                            continue;
                        t = tile_type_at(w, i, j);
                        if (!tr_tile_sets_falling((int32_t)t))
                            continue;
                        vx = (float)(i * 16);
                        vy = (float)(j * 16);
                        num9 = 16;
                        if (tile_half_at(w, i, j)) {
                            vy += 8.0f;
                            num9 -= 8;
                        }
                        if (vector2p.x + (float)num2 <= vx
                            || vector2p.x >= vx + 16.0f
                            || vector2p.y + (float)num3 <= vy
                            || vector2p.y >= vy + (float)num9)
                            continue;
                        if (vector3.y + (float)num3 <= vy) {
                            num7 = i;
                            num8 = j;
                            if (num7 != num5)
                                result.y = vy - (vector3.y + (float)num3);
                        } else if (vector3.x + (float)num2 <= vx
                                   && !tr_tile_sets_main_tile_solid_top((int32_t)t)) {
                            num5 = i;
                            num6 = j;
                            if (num6 != num8)
                                result.x = vx - (vector3.x + (float)num2);
                            if (num7 == num5)
                                result.y = vector.y;
                        } else if (vector3.x >= vx + 16.0f
                                   && !tr_tile_sets_main_tile_solid_top((int32_t)t)) {
                            num5 = i;
                            num6 = j;
                            if (num6 != num8)
                                result.x = vx + 16.0f - vector3.x;
                            if (num7 == num5)
                                result.y = vector.y;
                        } else if (vector3.y >= vy + (float)num9
                                   && !tr_tile_sets_main_tile_solid_top((int32_t)t)) {
                            num7 = i;
                            num8 = j;
                            result.y = vy + (float)num9 - vector3.y + 0.01f;
                            if (num8 == num6)
                                result.x = vector.x + 0.01f;
                        }
                    }
                }
                proj->velocity.x = result.x;
                proj->velocity.y = result.y;
            }
        } else if (proj->wet) {
            tr_tick_vec2_t before = proj->velocity;
            vel.x = proj->velocity.x;
            vel.y = proj->velocity.y;
            clipped = tr_tick_tile_collision(sim, vector2, vel, num2, num3,
                                             flag6, flag6, 1);
            proj->velocity.x = clipped.x;
            proj->velocity.y = clipped.y;
            if (proj->shimmer_wet) {
                wet_velocity.x = proj->velocity.x * 0.375f;
                wet_velocity.y = proj->velocity.y * 0.375f;
            } else if (proj->honey_wet) {
                wet_velocity.x = proj->velocity.x * 0.25f;
                wet_velocity.y = proj->velocity.y * 0.25f;
            } else {
                wet_velocity.x = proj->velocity.x * 0.5f;
                wet_velocity.y = proj->velocity.y * 0.5f;
            }
            if (proj->velocity.x != before.x)
                wet_velocity.x = proj->velocity.x;
            if (proj->velocity.y != before.y)
                wet_velocity.y = proj->velocity.y;
            if (!(proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type))) {
                rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            int32_t num4 = num2 < num3 ? num2 : num3;
            if (num4 < 3)
                num4 = 3;
            if (num4 > 16)
                num4 = 16;
            if (vec_len(proj->velocity) > (float)num4) {
                tr_tick_vec2_t vector9;
                tr_tick_vec2_t zero;
                tr_vec2_t vector10;
                float num5;
                float num6;
                int num7;

                vel.x = proj->velocity.x;
                vel.y = proj->velocity.y;
                clipped = tr_tick_tile_collision(sim, vector2, vel, num2,
                                                 num3, flag6, flag6, 1);
                num5 = vec_len(proj->velocity);
                num6 = (float)num4;
                vector9 = vec_safe_norm(proj->velocity);
                if (clipped.y == 0.0f)
                    vector9.y = 0.0f;
                zero.x = 0.0f;
                zero.y = 0.0f;
                vector10 = vector2;
                num7 = 0;
                while (num5 > 0.0f) {
                    float num8;
                    tr_vec2_t vector11;
                    tr_vec2_t vector12;
                    num7++;
                    if (num7 > 300)
                        break;
                    vector10 = vector2;
                    num8 = num5;
                    if (num8 > num6)
                        num8 = num6;
                    num5 -= num8;
                    vector11.x = vector9.x * num8;
                    vector11.y = vector9.y * num8;
                    vector12 = tr_tick_tile_collision(sim, vector2, vector11,
                                                      num2, num3, flag6, flag6,
                                                      1);
                    vector2.x += vector12.x;
                    vector2.y += vector12.y;
                    proj->velocity.x = vector12.x;
                    proj->velocity.y = vector12.y;
                    if (!(proj_type_ok(proj->type)
                          && tr_proj_sets_main_proj_pet(proj->type))) {
                        rc = apply_slope_sized(sim, proj, &vector2, num2, num3,
                                               &flag);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    flag2 = 1;
                    if (proj->owner == sim->world.my_player
                        && (vector2.x != vector10.x || vector2.y != vector10.y)
                        && !flag4) {
                        rc = switch_tiles_proj(sim, vector2, num2, num3, vector10,
                                               4);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    vector12.x = proj->velocity.x;
                    vector12.y = proj->velocity.y;
                    zero.x += vector12.x;
                    zero.y += vector12.y;
                }
                proj->velocity = zero;
                if (fabsf(proj->velocity.x - last_velocity.x) < 0.0001f)
                    proj->velocity.x = last_velocity.x;
                if (fabsf(proj->velocity.y - last_velocity.y) < 0.0001f)
                    proj->velocity.y = last_velocity.y;
                if (!(proj_type_ok(proj->type)
                      && tr_proj_sets_main_proj_pet(proj->type))) {
                    rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else {
                vel.x = proj->velocity.x;
                vel.y = proj->velocity.y;
                clipped = tr_tick_tile_collision(sim, vector2, vel, num2,
                                                 num3, flag6, flag6, 1);
                proj->velocity.x = clipped.x;
                proj->velocity.y = clipped.y;
                if (!(proj_type_ok(proj->type)
                      && tr_proj_sets_main_proj_pet(proj->type))) {
                    rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }

        if (!vec_eq(last_velocity, proj->velocity))
            flag = 1;

        if (flag) {
            if (proj->owner == sim->world.my_player && can_cut_tiles(sim, proj)
                && (proj->friendly || proj->hostile) && proj->damage > 0) {
                rc = cut_tile_id(sim, proj, 484, 14131);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            /* Next(3) is evaluated first. Projectile.cs 14160. */
            if (tr_rng_next_max(&sim->main_rand, 3, 14160u) == 0
                && proj->owner == sim->world.my_player && can_cut_tiles(sim, proj)
                && (proj->friendly || proj->hostile) && proj->damage > 0) {
                rc = cut_cracked_bricks(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->type == 691 || proj->type == 692 || proj->type == 693) {
                /* Projectile.cs 14190-14193. Seat; do not Kill. */
                rc = tr_projectile_ai_style_138_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 677 || proj->type == 678
                       || proj->type == 679) {
                /* Projectile.cs 14190-14193. Seat on the collided tile. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
            } else if (proj->type == 663 || proj->type == 665
                       || proj->type == 667) {
                /* Projectile.cs 14190-14192. Seat on the tile; do not Kill. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
            } else if (proj->type == 688 || proj->type == 689
                       || proj->type == 690) {
                /* Projectile.cs 14190-14192. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
            } else if (proj->type == 85) {
                /* Projectile.cs 14373-14376. */
                proj->velocity.x = last_velocity.x * 0.95f;
                proj->velocity.y = last_velocity.y * 0.95f;
                proj->position.x -= proj->velocity.x;
                proj->position.y -= proj->velocity.y;
            } else if (proj->type == 601) {
                /* Projectile.cs 14205-14217. Sound is presentation. */
                if (proj->owner == sim->world.my_player) {
                    rc = tr_projectile_try_placing_portal(sim, proj, last_velocity.x,
                                                          last_velocity.y);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 1020) {
                /* Projectile.cs 14198-14203. Bounce 0.25 on the hit axis. */
                if (proj->velocity.x != last_velocity.x
                    && fabsf(last_velocity.x) > 1.0f)
                    proj->velocity.x = (0.0f - last_velocity.x) * 0.25f;
                if (proj->velocity.y != last_velocity.y
                    && fabsf(last_velocity.y) > 1.0f)
                    proj->velocity.y = (0.0f - last_velocity.y) * 0.25f;
            } else if (proj->type == 434) {
                /* Projectile.cs 14194-14196. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                proj->num_updates = 0;
            } else if (proj->type == 985) {
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                proj->velocity = last_velocity;
                proj->velocity.x *= 0.01f;
                proj->velocity.y *= 0.01f;
                proj->local_ai[1] = 1.0f;
            } else if (proj->type == 451) {
                proj->ai[0] = 1.0f;
                proj->ai[1] = 0.0f;
                proj->net_update = 1;
                proj->velocity.x = last_velocity.x / 2.0f;
                proj->velocity.y = last_velocity.y / 2.0f;
            } else if (proj->type == 851) {
                /* Projectile.cs 14384-14390. */
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = (0.0f - last_velocity.x) * 0.8f;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = (0.0f - last_velocity.y) * 0.5f;
            } else if (proj->type == 645) {
                proj->ai[0] = 0.0f;
                proj->ai[1] = -1.0f;
                proj->net_update = 1;
            } else if (proj->type == 466 || proj->type == 580 || proj->type == 640) {
                /* Projectile.cs 14376-14382 (critters lane). */
                rc = tr_projectile_ai_style_088_on_tile_collide(sim, proj, last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 254) {
                /* Magnet Sphere. Projectile.cs 14510-14516: bounce. */
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = last_velocity.x * -1.0f;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = last_velocity.y * -1.0f;
            } else if (proj->type == 617) {
                /* Nebula Arcanum. Projectile.cs 14359-14365. */
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = (0.0f - last_velocity.x) * 0.35f;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = (0.0f - last_velocity.y) * 0.35f;
            } else if (proj->type == 606 || proj->type == 449 || proj->type == 440) {
                /* Scutlix, saucer and Laser Machinegun lasers. Projectile.cs 14366-14372: stop on the wall. */
                if (proj->ai[1] != 1.0f) {
                    proj->ai[1] = 1.0f;
                    proj->position.x += proj->velocity.x;
                    proj->position.y += proj->velocity.y;
                    proj->velocity = last_velocity;
                }
            } else if (proj->type == 502) {
                /* Meowmere cat. Projectile.cs 14307-14348. */
                rc = tr_projectile_ai_style_008_on_tile_collide_502(sim, proj, last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 532) {
                /* Bone Glove skull bounce. Projectile.cs 14257-14278. */
                int flag8 = 0;
                if (proj->velocity.x != last_velocity.x) {
                    proj->velocity.x = last_velocity.x * -0.75f;
                    flag8 = 1;
                }
                if ((proj->velocity.y != last_velocity.y && last_velocity.y > 2.0f)
                    || proj->velocity.y == 0.0f) {
                    proj->velocity.y = last_velocity.y * -0.75f;
                    flag8 = 1;
                }
                if (flag8) {
                    /* FNA Vector2.Length + Vector2 / float. Projectile.cs 14270-14277. */
                    float num18 = (float)sqrt((double)(last_velocity.x * last_velocity.x
                                                       + last_velocity.y * last_velocity.y))
                        / (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                               + proj->velocity.y * proj->velocity.y));
                    float inv18;
                    if (num18 == 0.0f)
                        num18 = 1.0f;
                    inv18 = 1.0f / num18;
                    proj->velocity.x *= inv18;
                    proj->velocity.y *= inv18;
                    proj->penetrate--;
                    rc = hit_tiles_vel(sim, proj, last_velocity);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (proj->type == 584) {
                /* Projectile.cs 14236-14256. Bounce 0.75 on the hit axis,
                 * then renormalize to the incoming speed. */
                int flag7 = 0;
                if (proj->velocity.x != last_velocity.x) {
                    proj->velocity.x = last_velocity.x * -0.75f;
                    flag7 = 1;
                }
                if ((proj->velocity.y != last_velocity.y && last_velocity.y > 2.0f)
                    || proj->velocity.y == 0.0f) {
                    proj->velocity.y = last_velocity.y * -0.75f;
                    flag7 = 1;
                }
                if (flag7) {
                    float num17 = sqrtf(last_velocity.x * last_velocity.x
                                        + last_velocity.y * last_velocity.y)
                        / (sqrtf(proj->velocity.x * proj->velocity.x
                                 + proj->velocity.y * proj->velocity.y));
                    if (num17 == 0.0f)
                        num17 = 1.0f;
                    proj->velocity.x /= num17;
                    proj->velocity.y /= num17;
                    proj->penetrate--;
                }
            } else if (proj->ai_style == 54) {
                /* Projectile.cs 14401-14407, before the projPet skip at 14427. */
                rc = tr_projectile_ai_style_054_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 533) {
                /* Deadly Sphere. Projectile.cs 14279-14304. */
                int flag9 = 0;

                if (proj->velocity.x != last_velocity.x) {
                    proj->velocity.x = last_velocity.x * (0.0f - 1.0f);
                    flag9 = 1;
                }
                if (proj->velocity.y != last_velocity.y || proj->velocity.y == 0.0f) {
                    proj->velocity.y = last_velocity.y * (0.0f - 1.0f) * 0.5f;
                    flag9 = 1;
                }
                if (flag9) {
                    float lv = (float)sqrt((double)(last_velocity.x * last_velocity.x
                                                    + last_velocity.y * last_velocity.y));
                    float cv = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                                    + proj->velocity.y * proj->velocity.y));
                    float num20 = lv / cv, inv;

                    if (num20 == 0.0f)
                        num20 = 1.0f;
                    inv = 1.0f / num20;
                    proj->velocity.x *= inv;
                    proj->velocity.y *= inv;
                    if (proj->ai[0] == 7.0f && (double)proj->velocity.y < -0.1)
                        proj->velocity.y += 0.1f;
                    if (proj->ai[0] >= 6.0f && proj->ai[0] < 9.0f) {
                        tr_tick_vec2_t keep = proj->velocity;

                        proj->velocity = last_velocity; /* HitTiles(position, lastVelocity) */
                        rc = tr_projectile_hit_tiles(sim, proj);
                        proj->velocity = keep;
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    proj->local_ai[2] += 30.0f;
                }
            } else if ((proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type))
                       || proj->type == 500 || proj->type == 820 || proj->ai_style == 160
                       || proj->type == 650 || proj->type == 882 || proj->type == 888
                       || proj->type == 894 || proj->type == 895 || proj->type == 898
                       || proj->type == 901 || proj->type == 957) {
                /* Projectile.cs 14427: pets, the listed light pets, type 820
                 * (Chum), and kites (aiStyle 160) skip default OnTileCollide
                 * Kill. Velocity is already clipped. */
            } else if (proj->ai_style == 39) {
                /* Projectile.cs 14939-14957. Type 190 is not 33/106 and not
                 * aiStyle 3: ai[0] = 1 only. Sound skipped under dedServ. */
                rc = tr_projectile_hit_tiles(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                if (proj->type == 33 || proj->type == 106) {
                    if (proj->velocity.x != last_velocity.x)
                        proj->velocity.x = 0.0f - last_velocity.x;
                    if (proj->velocity.y != last_velocity.y)
                        proj->velocity.y = 0.0f - last_velocity.y;
                } else {
                    proj->ai[0] = 1.0f;
                }
                proj->net_update = 1;
            } else if (proj->ai_style == 3 || proj->ai_style == 109) {
                /* Projectile.cs 14959-14983. Sound skipped under dedServ. */
                if (proj->type == 106) {
                    /* Projectile.LightDisc_Bounce. Projectile.cs 15147-15157.
                     * Argument RNG always runs; NewDustPerfect culls. */
                    tr_tick_vec2_t hit;
                    tr_tick_vec2_t normal;
                    tr_tick_vec2_t nrm;
                    hit = entity_center(proj->position, proj->width,
                                        proj->height);
                    nrm = vec_safe_norm(proj->velocity);
                    if (nrm.x == 0.0f && nrm.y == 0.0f)
                        nrm.x = 1.0f;
                    hit.x += nrm.x * 8.0f * proj->scale;
                    hit.y += nrm.y * 8.0f * proj->scale;
                    normal.x = (proj->velocity.x != last_velocity.x)
                        ? (float)(-math_sign_f(last_velocity.x)) : 0.0f;
                    normal.y = (proj->velocity.y != last_velocity.y)
                        ? (float)(-math_sign_f(last_velocity.y)) : 0.0f;
                    rc = light_disc_bounce(sim, proj, hit, normal);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                rc = tr_projectile_hit_tiles(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                if (proj->type == 33 || proj->type == 106 || proj->type == 866) {
                    if (proj->velocity.x != last_velocity.x)
                        proj->velocity.x = 0.0f - last_velocity.x;
                    if (proj->velocity.y != last_velocity.y)
                        proj->velocity.y = 0.0f - last_velocity.y;
                } else {
                    proj->ai[0] = 1.0f;
                    if (proj->type != 383) {
                        /* 0f - v, not unary minus: +0 stays +0. Projectile.cs 14977. */
                        proj->velocity.x = 0.0f - last_velocity.x;
                        proj->velocity.y = 0.0f - last_velocity.y;
                    }
                }
                proj->net_update = 1;
            } else if (proj->ai_style == 13 || proj->ai_style == 69) {
                /* Projectile.cs 14959-14983. Sound skipped under dedServ.
                 * Styles 13 and 69 do not reverse velocity. */
                rc = tr_projectile_hit_tiles(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                proj->ai[0] = 1.0f;
                proj->net_update = 1;
            } else if (proj->ai_style == 8) {
                rc = tr_projectile_ai_style_008_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 9) {
                rc = tr_projectile_ai_style_009_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 14 && proj->type != 515) {
                /* Bouncy Glowstick 515 takes the bouncy arm at Projectile.cs
                 * 14477, which comes before aiStyle 14 (15022). */
                if (proj->type == 870) {
                    rc = tr_projectile_ai_style_170_style14_on_tile_collide(
                        sim, proj, last_velocity);
                } else {
                    rc = tr_projectile_ai_style_014_on_tile_collide(sim, proj,
                                                                    last_velocity);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 15) {
                rc = tr_projectile_ai_style_015_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
                /* AI_015_HandleMovementCollision(ref wetVelocity, ...) ends
                 * with if (wet) wetVelocity = velocity. Projectile.cs 14920,
                 * 30979-30980. */
                if (proj->wet)
                    wet_velocity = proj->velocity;
            } else if (proj->ai_style == 25) {
                rc = tr_projectile_ai_style_025_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 861) {
                /* Football. Projectile.cs 14408-14423. */
                float num27 = proj->ai[1] == 1.0f ? -0.6f : -1.0f;

                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = last_velocity.x * num27;
                if (proj->velocity.y != last_velocity.y && (double)last_velocity.y > 0.7)
                    proj->velocity.y = last_velocity.y * num27;
                if (fabsf(proj->velocity.y) < 0.5f)
                    proj->velocity.y = 0.0f;
                if (proj->ai[1] != 1.0f)
                    proj->net_update = 1;
                proj->ai[1] = 1.0f;
            } else if ((proj->type >= 515 && proj->type <= 517) || proj->type == 637) {
                /* Bouncy explosives. Projectile.cs 14477-14483. */
                if (proj->velocity.x != last_velocity.x && fabsf(last_velocity.x) > 1.0f)
                    proj->velocity.x = last_velocity.x * -0.9f;
                if (proj->velocity.y != last_velocity.y && fabsf(last_velocity.y) > 1.0f)
                    proj->velocity.y = last_velocity.y * -0.9f;
            } else if (proj->type == 681) {
                /* Projectile.cs 14500-14502. */
                proj->time_left = 4;
            } else if (proj->type == 225 || proj->type == 285) {
                /* Chlorophyte Arrow 225 (Projectile.cs 14517-14537) and Nano
                 * Bullet 285 (14538-14562) ricochets. */
                int c225 = proj->type == 225;

                proj->ai[1] += 1.0f;
                if (proj->ai[1] == 1.0f)
                    proj->damage = (int32_t)((float)proj->damage * 0.66f);
                if (proj->ai[1] >= (c225 ? 4.0f : 2.0f))
                    return tr_projectile_kill(sim, proj);
                if (c225) {
                    proj->velocity.x = 0.0f - last_velocity.x;
                    proj->velocity.y = 0.0f - last_velocity.y;
                } else {
                    if (proj->velocity.x != last_velocity.x)
                        proj->velocity.x = last_velocity.x * -1.0f;
                    if (proj->velocity.y != last_velocity.y)
                        proj->velocity.y = last_velocity.y * -1.0f;
                }
                rc = ricochet_retarget(sim, proj, c225);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 16
                       || (proj_type_ok(proj->type)
                           && tr_proj_sets_explosive(proj->type))) {
                /* Projectile.cs 15091-15108. */
                if (proj->velocity.x != last_velocity.x) {
                    proj->velocity.x = last_velocity.x * -0.4f;
                    if (proj->type == 29)
                        proj->velocity.x *= 0.8f;
                }
                if (proj->velocity.y != last_velocity.y
                    && (double)last_velocity.y > 0.7 && proj->type != 102) {
                    proj->velocity.y = last_velocity.y * -0.4f;
                    if (proj->type == 29)
                        proj->velocity.y *= 0.8f;
                }
                if (proj->type == 134 || proj->type == 137 || proj->type == 140
                    || proj->type == 143 || proj->type == 303
                    || (proj->type >= 338 && proj->type <= 341)
                    || proj->type == 776 || proj->type == 780
                    || proj->type == 793 || proj->type == 796
                    || proj->type == 799 || proj->type == 784
                    || proj->type == 787 || proj->type == 790
                    || proj->type == 803 || proj->type == 804
                    || proj->type == 808 || proj->type == 809
                    || proj->type == 810 || proj->type == 805
                    || proj->type == 806 || proj->type == 807
                    || proj->type == 930) {
                    proj->velocity.x *= 0.0f;
                    proj->velocity.y *= 0.0f;
                    proj->alpha = 255;
                    proj->time_left = 3;
                }
            } else if (proj->type == 36) {
                /* Meteor Shot. Projectile.cs 14889-14903. Sound skipped. */
                if (proj->penetrate > 1) {
                    rc = tr_projectile_hit_tiles(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                    proj->penetrate--;
                    if (proj->velocity.x != last_velocity.x)
                        proj->velocity.x = 0.0f - last_velocity.x;
                    if (proj->velocity.y != last_velocity.y)
                        proj->velocity.y = 0.0f - last_velocity.y;
                } else {
                    rc = tr_projectile_kill(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (proj->ai_style == 17) {
                rc = tr_projectile_ai_style_017_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 21) {
                rc = tr_projectile_ai_style_021_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 32) {
                rc = tr_projectile_ai_style_032_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 33) {
                rc = tr_projectile_ai_style_033_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 308 || proj->type == 377 || proj->type == 966) {
                /* Sentries: no OnTileCollide action. Projectile.cs 14596. */
            } else if (proj->ai_style == 48) {
                rc = tr_projectile_ai_style_048_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 24) {
                rc = tr_projectile_ai_style_024_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 49) {
                rc = tr_projectile_ai_style_049_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if ((proj->type == 181 || proj->type == 189 || proj->type == 357
                        || proj->type == 566) && proj->penetrate > 0) {
                /* Projectile.cs 14747-14756. */
                if (proj->type == 357)
                    proj->damage = (int32_t)((double)proj->damage * 0.9);
                proj->penetrate--;
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = 0.0f - last_velocity.x;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = 0.0f - last_velocity.y;
            } else if (proj->type == 307 && proj->ai[1] < 5.0f) {
                /* Projectile.cs 14758-14764. */
                proj->ai[1] += 1.0f;
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = 0.0f - last_velocity.x;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = 0.0f - last_velocity.y;
            } else if (proj->ai_style == 68) {
                /* Projectile.cs 15110-15115: velocity *= 0f keeps the sign. */
                proj->velocity.x *= 0.0f;
                proj->velocity.y *= 0.0f;
                proj->alpha = 255;
                proj->time_left = 3;
                proj->net_update = 1;
            } else if (proj->type == 477) {
                /* Crystal Dart bounce and retarget. Projectile.cs 14597-14635. */
                if (proj->velocity.y != last_velocity.y || proj->velocity.x != last_velocity.x) {
                    proj->penetrate--;
                    if (proj->penetrate <= 0) {
                        rc = tr_projectile_kill(sim, proj);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    if (proj->velocity.x != last_velocity.x)
                        proj->velocity.x = 0.0f - last_velocity.x;
                    if (proj->velocity.y != last_velocity.y)
                        proj->velocity.y = 0.0f - last_velocity.y;
                }
                if (proj->penetrate > 0 && proj->owner == sim->world.my_player) {
                    rc = tr_projectile_crystal_dart_retarget(sim, proj, -1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (proj->type == 311 || proj->type == 312) {
                /* Candy Corn / Jack 'O Lantern bounce. Projectile.cs 14660-14684. */
                if (proj->velocity.x != last_velocity.x) {
                    proj->velocity.x = 0.0f - last_velocity.x;
                    proj->ai[1] += 1.0f;
                }
                if (proj->velocity.y != last_velocity.y) {
                    proj->velocity.y = 0.0f - last_velocity.y;
                    proj->ai[1] += 1.0f;
                }
                if (proj->type == 311 && proj->ai[1] > 4.0f) {
                    rc = tr_projectile_kill(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (proj->type == 522 || proj->type == 620) {
                /* Crystal Serpent shards bounce. Projectile.cs 14685-14690. */
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = 0.0f - last_velocity.x;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = 0.0f - last_velocity.y;
            } else if (proj->ai_style == 96) {
                rc = tr_projectile_ai_style_096_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 99) {
                rc = tr_projectile_ai_style_099_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 496) {
                /* Projectile.cs 14645-14658. Bounce when the clipped axis is
                 * under 1; otherwise Kill. Kill does not skip the other axis. */
                if (proj->velocity.x != last_velocity.x) {
                    if (fabsf(proj->velocity.x) < 1.0f)
                        proj->velocity.x = 0.0f - last_velocity.x;
                    else {
                        rc = tr_projectile_kill(sim, proj);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                if (proj->velocity.y != last_velocity.y) {
                    if (fabsf(proj->velocity.y) < 1.0f)
                        proj->velocity.y = 0.0f - last_velocity.y;
                    else {
                        rc = tr_projectile_kill(sim, proj);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            } else if (proj->type == 379) {
                rc = tr_projectile_ai_style_063_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 409) {
                rc = tr_projectile_ai_style_071_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 444) {
                rc = tr_projectile_ai_style_078_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 93) {
                rc = tr_projectile_ai_style_093_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 61) {
                rc = tr_projectile_ai_style_061_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 921 || proj->type == 926 || proj->type == 937) {
                /* Projectile.cs 14484-14491 (critters lane; 937 npc lane). */
                if (proj->velocity.x != last_velocity.x && fabsf(last_velocity.x) > 1.0f)
                    proj->velocity.x = last_velocity.x * -0.4f;
                if (proj->velocity.y != last_velocity.y && fabsf(last_velocity.y) > 1.0f)
                    proj->velocity.y = last_velocity.y * -0.95f;
                proj->penetrate--;
            } else if (proj->type == 604) {
                /* Projectile.cs 14453-14458. */
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = 0.0f - last_velocity.x;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = 0.0f - last_velocity.y;
            } else if (proj->type == 855) {
                /* Projectile.cs 14316-14324. */
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = 0.0f - last_velocity.x;
                if (proj->velocity.y != last_velocity.y) {
                    proj->velocity.y = 0.0f - last_velocity.y;
                    if (last_velocity.y < 0.0f)
                        proj->velocity.y *= 0.25f;
                }
            } else if (proj->type == 969) {
                /* Projectile.cs 14493-14499. */
                if (proj->velocity.x != last_velocity.x && fabsf(last_velocity.x) > 1.0f)
                    proj->velocity.x = last_velocity.x * -0.75f;
                if (proj->velocity.y != last_velocity.y && fabsf(last_velocity.y) > 1.0f)
                    proj->velocity.y = last_velocity.y * -0.75f;
            } else if (proj->type == 931) {
                /* Projectile.cs 14562-14567. */
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = last_velocity.x * -1.0f;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = last_velocity.y * -1.0f;
            } else if (proj->type == 870) {
                /* Projectile.cs 15116-15121. After aiStyle 68, before Kill. */
                rc = tr_projectile_ai_style_170_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                /* Default: position += velocity; Kill(). Projectile.cs 15123-15126. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* UpdatePosition. Projectile.cs 15236-15269. aiStyle 4 and 84
     * return without adding velocity. Style 84 is re-anchored in VanillaAI.
     * Types 756 and 961 (Sharp Tears) also skip. Type 933 (Zenith) is in the
     * same UpdatePosition skip list. Projectile.cs 15238. */
    if (proj->ai_style == 4 || proj->ai_style == 84 || proj->ai_style == 148) {
        /* Style 4, 84, and 148 do not add velocity. Projectile.cs 15238. */
    } else if (proj->type == 818) {
        /* Type 818 skips velocity add. Projectile.cs 15238. */
    } else if (proj->type == 756 || proj->type == 961 || proj->type == 933) {
        /* Sharp tears stay tile-anchored. Type 933 (Zenith) skips velocity. */
    } else if (proj->ai_style == 38) {
        /* Style 38 skips velocity add. Projectile.cs 15238. */
    } else if ((proj->type == 440 || proj->type == 449 || proj->type == 606)
               && proj->ai[1] == 1.0f) {
        /* Charged blaster hold skips velocity add. Projectile.cs 15238. */
    } else if (proj->type == 540) {
        /* Type 540 skips velocity add. Projectile.cs 15238. */
    } else if (proj->ai_style == 7 && proj->ai[0] == 2.0f) {
        /* Latched grappling hook skips velocity add. Projectile.cs 15238. */
    } else if (proj_type_ok(proj->type) && tr_proj_sets_is_agolf_ball(proj->type)) {
        /* Golf balls skip UpdatePosition. Projectile.cs 15238. */
    } else if (proj->type == 856) {
        /* Stellar Tune note skips velocity add. Projectile.cs 15238. */
    } else if (proj->ai_style == 93 && proj->ai[0] < 0.0f) {
        /* Stuck nail follows the NPC; skip velocity add. Projectile.cs 15238. */
    } else if (proj->wet) {
        proj->position.x += wet_velocity.x;
        proj->position.y += wet_velocity.y;
    } else {
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
    }

    if (proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type)
        && proj->tile_collide) {
        /* Projectile.UpdatePosition. Projectile.cs 15249-15268. */
        int fall = 0;
        tr_vec2_t ppos;
        tr_vec2_t pvel;
        tr_vec4_t slope;
        if (proj->ai_style == 62)
            fall = 1;
        if (proj->type == 317 || proj->type == 387 || proj->type == 388
            || proj->type == 533 || proj->type == 759)
            fall = 1;
        ppos.x = proj->position.x;
        ppos.y = proj->position.y;
        pvel.x = proj->velocity.x;
        pvel.y = proj->velocity.y;
        slope = tr_tick_slope_collision(sim, ppos, pvel, proj->width,
                                        proj->height, 0.0f, fall);
        proj->position.x = slope.x;
        proj->position.y = slope.y;
        proj->velocity.x = slope.z;
        proj->velocity.y = slope.w;
    }

    if (!flag2 && !flag4 && proj->owner == sim->world.my_player
        && (proj->tile_collide || flag5)
        && !vec_eq(proj->position, proj->old_position)) {
        tr_vec2_t cur;
        tr_vec2_t oldp;
        int32_t sw = (override_width != -1) ? override_width : proj->width;
        int32_t sh = (override_height != -1) ? override_height : proj->height;
        cur.x = proj->position.x;
        cur.y = proj->position.y;
        oldp.x = proj->old_position.x;
        oldp.y = proj->old_position.y;
        /* Projectile.cs 15136-15141. Integer half-width when overridden. */
        if (override_width != -1 || override_height != -1) {
            cur.x = proj->position.x + (float)(proj->width / 2)
                - (float)(sw / 2);
            cur.y = proj->position.y + (float)(proj->height / 2)
                - (float)(sh / 2);
            oldp.x = proj->old_position.x + (float)(proj->width / 2)
                - (float)(sw / 2);
            oldp.y = proj->old_position.y + (float)(proj->height / 2)
                - (float)(sh / 2);
        }
        rc = switch_tiles_proj(sim, cur, sw, sh, oldp, 4);
        if (rc != TR_TICK_OK)
            return rc;
    }
    (void)override_width;
    (void)override_height;
    return TR_TICK_OK;
}

static int should_use_wind(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.ShouldUseWindPhysics. Projectile.cs 16398-16430. */
    if (!sim->world.wind_physics)
        return 0;
    if (proj_type_ok(proj->type)
        && !tr_proj_sets_wind_physics_immunity_is_null(proj->type))
        return !tr_proj_sets_wind_physics_immunity(proj->type);
    switch (proj->ai_style) {
    case 1:
    case 2:
    case 8:
    case 10:
    case 14:
    case 16:
    case 17:
    case 21:
    case 24:
    case 28:
    case 29:
    case 32:
    case 33:
    case 34:
    case 35:
    case 49:
    case 72:
    case 93:
    case 96:
    case 106:
        return 1;
    default:
        return 0;
    }
}

static int automatically_changes_direction(const tr_tick_projectile_t *proj)
{
    /* Projectile.AutomaticallyChangesDirection. Projectile.cs 13502-13508. */
    if ((proj->ai_style == 3 && proj->ai[0] == 1.0f)
        || (proj->ai_style == 7 && proj->ai[0] == 1.0f)
        || (proj->ai_style == 13 && proj->ai[0] == 1.0f)
        || proj->ai_style == 65 || proj->ai_style == 69
        || proj->ai_style == 114 || proj->ai_style == 123
        || proj->ai_style == 112 || proj->manual_direction_change
        || proj->ai_style == 67 || proj->ai_style == 26
        || proj->ai_style == 15)
        return 0;
    return proj->ai_style != 150;
}

static int splash_dummy_writes(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int lava, int honey, uint32_t site)
{
    /* Projectile.cs 13149-13211 / 13221-13285: ten Dust.NewDust(pos,
     * width + 12, 24, type) with field writes on Main.dust[idx] (6000 when
     * culled). The water arm of the exit splash (13263) has no -8 offset.
     * SoundEngine is presentation. */
    float px = proj->position.x - 6.0f;
    float py = proj->position.y + (float)(proj->height / 2) - 8.0f;
    int32_t dtype;
    int n, rc;
    float dy;

    if (lava) {
        dtype = 35;
        dy = 1.5f;
    } else if (honey) {
        dtype = 152;
        dy = 1.0f;
    } else {
        /* Dust.dustWater Dust.cs 375-404. */
        switch (sim->world.water_style) {
        case 2: dtype = 98; break;
        case 3: dtype = 99; break;
        case 4: dtype = 100; break;
        case 5: dtype = 101; break;
        case 6: dtype = 102; break;
        case 7: dtype = 103; break;
        case 8: dtype = 104; break;
        case 9: dtype = 105; break;
        case 10: dtype = 123; break;
        case 12: dtype = 288; break;
        default: dtype = 33; break;
        }
        dy = 4.0f;
        if (site == 13263u)
            py = proj->position.y + (float)(proj->height / 2);
    }
    for (n = 0; n < 10; n++) {
        int32_t idx = 6000;
        tr_tick_dust_t *obj;

        rc = tr_npc_dust_new(sim, px, py, proj->width + 12, 24, dtype, 0.0f, 0.0f, 0, 0, 0, 0,
                             0, 1.0f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        obj = tr_npc_dust_obj(sim, idx);
        if (!obj)
            continue;
        obj->velocity_y -= dy;
        obj->velocity_x *= 2.5f;
        obj->scale = 1.3f;
        obj->alpha = 100;
        obj->no_gravity = 1u;
    }
    return TR_TICK_OK;
}

static int shimmer_splash(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Ten NewDust(position - (6, -(h / 2 - 8)), width + 12, 24, 308): vel.Y
     * -= 4, vel.X *= 2.5, scale 1.3, noGravity, then a Next(6) colour.
     * Projectile.cs 13150-13173 (entry) and 13224-13247 (exit). */
    static const uint8_t k_col[4][3] = {
        { 255, 255, 210 }, { 190, 245, 255 }, { 255, 150, 255 }, { 190, 175, 255 }
    };
    float px = proj->position.x - 6.0f;
    float py = proj->position.y + (float)(proj->height / 2) - 8.0f;
    int n;

    for (n = 0; n < 10; n++) {
        int32_t ds = 6000, pick;
        float vx = 0.0f, vy = 0.0f;
        int rc = tr_npc_dust_new(sim, px, py, proj->width + 12, 24, 308, 0.0f, 0.0f, 0, 0, 0, 0,
                                 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK) {
            vy -= 4.0f;
            vx *= 2.5f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        pick = tr_rng_next_max(&sim->main_rand, 6, 13158u);
        if (pick > 3)
            pick = 3;
        rc = tr_npc_dust_set_color(sim, ds, "color", k_col[pick][0], k_col[pick][1],
                                   k_col[pick][2], 255);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int wet_section(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_vec2_t pos;
    int flag;
    int flag2;
    int rc;

    /* Projectile.cs 13102-13297. */
    if (proj->ignore_water)
        return TR_TICK_OK;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    flag = tr_tick_lava_collision(sim, pos, proj->width, proj->height);
    flag2 = tr_tick_wet_collision(sim, pos, proj->width, proj->height);
    if (flag)
        proj->lava_wet = 1;
    if (sim->world.collision_honey)
        proj->honey_wet = 1;
    if (sim->world.collision_shimmer)
        proj->shimmer_wet = 1;
    if (proj->wet && !proj->lava_wet) {
        if (proj->type == 85 || proj->type == 15 || proj->type == 188) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 2) {
            /* Projectile.cs 13126-13128. Fire arrow becomes a wooden arrow. */
            proj->type = 1;
            proj->light = 0.0f;
        }
    }
    if (proj->type == 34) {
        /* Projectile.cs 13132-13137. Flamelash dies in water, not lava. */
        if (proj->wet && !proj->lava_wet) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->lava_wet) {
            proj->lava_wet = 0;
            proj->wet = 0;
            flag2 = 0;
        }
    }
    if (proj->type == 80) {
        /* Projectile.cs 13140-13145. */
        flag2 = 0;
        proj->wet = 0;
        if (flag && proj->ai[0] >= 0.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (flag2) {
        if (proj->type != 155 && proj->wet_count == 0 && !proj->wet) {
            if (proj->shimmer_wet) {
                /* Projectile.cs 13150-13173 / 13224-13247. Sound is presentation. */
                rc = shimmer_splash(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                rc = splash_dummy_writes(sim, proj, flag, proj->honey_wet, 13188u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->wet = 1;
    } else if (proj->wet) {
        proj->wet = 0;
        if (proj->type == 155) {
            proj->velocity.y *= 0.5f;
        } else if (proj->wet_count == 0) {
            proj->wet_count = 10;
            if (proj->shimmer_wet) {
                /* Projectile.cs 13150-13173 / 13224-13247. Sound is presentation. */
                rc = shimmer_splash(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                rc = splash_dummy_writes(sim, proj, proj->lava_wet, proj->honey_wet,
                                         proj->lava_wet ? 13276u : 13263u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (!proj->wet) {
        proj->lava_wet = 0;
        proj->honey_wet = 0;
        proj->shimmer_wet = 0;
    }
    if (proj->wet_count > 0)
        proj->wet_count--;
    return TR_TICK_OK;
}

static int shimmer_submerged(const tr_tick_sim_t *sim,
                             const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 16621-16624 / 16638-16641. Center.X and position.Y. */
    const tr_world_t *w;
    int32_t num;
    int32_t num2;

    w = &sim->ck->world;
    num = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2)) / 16.0f);
    num2 = tr_f32_to_i32(proj->position.y / 16.0f);
    if (!tile_in_world(w, num, num2) || !w->liquid)
        return 0;
    if (w->liquid[tr_tile_id(w, num, num2)].amount != 255)
        return 0;
    if ((w->liquid[tr_tile_id(w, num, num2)].flags & TR_LIQUID_TYPE_MASK)
        != (uint8_t)TR_LIQUID_SHIMMER)
        return 0;
    if (!tile_in_world(w, num, num2 - 1))
        return 0;
    if (w->liquid[tr_tile_id(w, num, num2 - 1)].amount <= 0)
        return 0;
    if ((w->liquid[tr_tile_id(w, num, num2 - 1)].flags & TR_LIQUID_TYPE_MASK)
        != (uint8_t)TR_LIQUID_SHIMMER)
        return 0;
    return 1;
}

static int projectile_shimmer(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int explosive;
    int rc;

    /* Projectile.Shimmer Projectile.cs 16604-16709. Unmatched styles
     * including bobber 61 are a no-op; AI_061 handles shimmerWet. */
    if (proj->hostile)
        return TR_TICK_OK;
    if (proj->ai_style == 99 && proj->ai[0] == -1.0f)
        return TR_TICK_OK;
    if (proj->ai_style == 15 && (proj->ai[0] == 2.0f || proj->ai[0] == 4.0f))
        return TR_TICK_OK;
    explosive = (proj->type >= 0 && proj->type < TR_PROJ_SETS_COUNT
                 && tr_proj_sets_explosive(proj->type)) ? 1 : 0;
    if (proj->type == 502) {
        proj->velocity.y -= 0.4f;
        proj->time_left -= 5;
        return TR_TICK_OK;
    }
    if (proj->type == 469 || proj->type == 181) {
        proj->velocity.y -= 0.2f;
        if (proj->type == 469 && proj->velocity.y < 0.0f)
            return tr_projectile_kill(sim, proj);
        return TR_TICK_OK;
    }
    if (proj->type == 819 || proj->type == 117 || proj->type == 474
        || proj->type == 225 || proj->type == 103 || proj->type == 2
        || proj->type == 82 || proj->type == 120 || proj->type == 172
        || proj->type == 41 || proj->type == 91 || proj->type == 278
        || proj->type == 5 || proj->type == 639 || proj->type == 631
        || proj->type == 495 || proj->type == 4 || proj->type == 282
        || proj->type == 1 || proj->type == 81) {
        proj->velocity.y -= 0.4f;
        return TR_TICK_OK;
    }
    if (proj->ai_style == 1 || proj->ai_style == 16 || explosive
        || proj->ai_style == 40) {
        if (shimmer_submerged(sim, proj))
            return tr_projectile_kill(sim, proj);
        if (proj->velocity.y > 0.0f) {
            proj->velocity.y *= -1.0f;
            proj->net_update = 1;
            if (proj->time_left > 600)
                proj->time_left = 600;
            proj->time_left -= 60;
            proj->shimmer_wet = 0;
            proj->wet = 0;
        }
        return TR_TICK_OK;
    }
    if (proj->ai_style == 5 || proj->ai_style == 8 || proj->ai_style == 21
        || proj->ai_style == 28 || proj->ai_style == 29 || proj->ai_style == 33
        || proj->ai_style == 36 || proj->ai_style == 47 || proj->ai_style == 93
        || proj->ai_style == 115 || proj->ai_style == 151 || proj->ai_style == 152) {
        if (shimmer_submerged(sim, proj))
            return tr_projectile_kill(sim, proj);
        if (proj->velocity.y > 0.0f) {
            proj->velocity.y *= -1.0f;
            proj->net_update = 1;
            proj->shimmer_wet = 0;
            proj->wet = 0;
        }
        return TR_TICK_OK;
    }
    if (proj->ai_style == 15) {
        if (proj->velocity.y > 0.0f) {
            proj->velocity.y *= -1.0f;
            proj->net_update = 1;
        }
        proj->velocity.y -= 0.4f;
        if (proj->velocity.y < -8.0f)
            proj->velocity.y = -8.0f;
        return TR_TICK_OK;
    }
    if (proj->ai_style == 99) {
        if (proj->velocity.y > 0.0f) {
            proj->velocity.y *= -1.0f;
            proj->net_update = 1;
            proj->shimmer_wet = 0;
            proj->wet = 0;
        }
        if (proj->velocity.y > -8.0f)
            proj->velocity.y = -8.0f;
        return TR_TICK_OK;
    }
    if (proj->ai_style == 7 || proj->ai_style == 9 || proj->ai_style == 13
        || proj->ai_style == 35 || proj->ai_style == 53 || proj->ai_style == 130
        || proj->ai_style == 134 || proj->ai_style == 137 || proj->ai_style == 138
        || proj->ai_style == 149 || proj->ai_style == 160)
        return tr_projectile_kill(sim, proj);
    if (proj->ai_style == 2) {
        proj->velocity.y -= 0.7f;
        if (proj->type == 936 && !sim->world.npc_unlocked_slime_rainbow_spawn
            && proj->velocity.y < 0.0f) {
            if (proj->time_left > 5)
                proj->time_left = 5;
            /* Projectile.cs 16680-16690. SendData(7) is net sync and
             * CheckAchievement_RealEstateAndTownSlimes is achievement
             * presentation; neither writes sim state. NewNPC defaults
             * Start = 0, Target = 255 (NPC.cs 65250). Same shape as the
             * item lane spawn (Item.cs 49143-49146). */
            if (sim->world.net_mode != 1) {
                int32_t slot;
                sim->world.npc_unlocked_slime_rainbow_spawn = 1;
                rc = tr_npc_new(sim,
                                tr_f32_to_i32(proj->position.x
                                              + (float)(proj->width / 2)) + 4,
                                tr_f32_to_i32(proj->position.y
                                              + (float)(proj->height / 2)),
                                681, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP
                    && slot < sim->npc_count) {
                    sim->npcs[slot].velocity = proj->velocity;
                    sim->npcs[slot].net_update = 1;
                }
            }
            return TR_TICK_OK;
        }
        proj->time_left -= 20;
        return TR_TICK_OK;
    }
    if (proj->ai_style == 14 || ((proj->ai_style == 16 || explosive) && 0)) {
        if (proj->time_left > 3000)
            proj->time_left -= 60;
        proj->velocity.y -= 0.5f;
        return TR_TICK_OK;
    }
    if (proj->ai_style == 25 || proj->ai_style == 17) {
        if (proj->velocity.y > 10.0f)
            proj->velocity.y *= 0.97f;
        proj->velocity.y -= 0.7f;
        if (proj->velocity.y < -10.0f)
            proj->velocity.y = -10.0f;
        return TR_TICK_OK;
    }
    (void)rc;
    return TR_TICK_OK;
}

static int post_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                   tr_tick_vec2_t wet_velocity, int32_t slot, int *stop_update)
{
    int rc;
    int32_t cx;
    int32_t cy;
    const tr_world_t *w;
    float absx;

    *stop_update = 0;
    /* Projectile.cs 13091-13497. */
    if (should_use_wind(sim, proj)) {
        float center_x = proj->position.x + (float)(proj->width / 2);
        float center_y = proj->position.y + (float)(proj->height / 2);
        w = &sim->ck->world;
        cx = tr_f32_to_i32(center_x / 16.0f);
        cy = tr_f32_to_i32(center_y / 16.0f);
        if ((double)center_y < sim->world.world_surface * 16.0
            && tile_in_world(w, cx, cy)
            && tile_wall_at(w, cx, cy) == 0) {
            int wind_opp = (proj->velocity.x > 0.0f
                            && sim->world.wind_speed_current < 0.0f)
                || (proj->velocity.x < 0.0f
                    && sim->world.wind_speed_current > 0.0f);
            absx = fabsf(proj->velocity.x);
            if ((wind_opp
                 || absx < fabsf(sim->world.wind_speed_current
                                 * sim->world.wind_physics_strength) * 180.0f)
                && absx < 16.0f) {
                proj->velocity.x += sim->world.wind_speed_current
                    * sim->world.wind_physics_strength;
            }
        }
    }

    if (proj->owner < 255) {
        int32_t owner = proj->owner;
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && !sim->players[owner].active) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 242 || proj->type == 302 || proj->type == 638)
        proj->wet = 0;

    rc = wet_section(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->shimmer_wet) {
        rc = projectile_shimmer(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    proj->old_position = proj->position;
    proj->old_direction = proj->direction;
    rc = handle_movement(sim, proj, wet_velocity);
    if (rc != TR_TICK_OK)
        return rc;

    if (automatically_changes_direction(proj)) {
        if (proj->velocity.x < 0.0f)
            proj->direction = -1;
        else
            proj->direction = 1;
    }

    if (!proj->active) {
        *stop_update = 1;
        return TR_TICK_OK;
    }

    /* Projectile.ProjLight Projectile.cs 13315 (light.c per-frame light). */
    {
        int rcl = proj_light(sim, proj);
        if (rcl != TR_TICK_OK)
            return rcl;
    }

    if (!proj->npc_proj && proj->friendly) {
        int32_t owner = proj->owner;
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && sim->players[owner].magic_quiver && proj->extra_updates < 1
            && proj->arrow)
            proj->extra_updates = 1;
    }

    if (proj->type == 2 || proj->type == 82) {
        /* Projectile.cs 13319. Dust.NewDust is screen-culled before RNG. */
        int32_t ds = 6000;
        int rcd = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                  proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);

        if (rcd != TR_TICK_OK)
            return rcd;
    } else if (proj->type == 172) {
        /* Projectile.cs 13321-13323. Real Dust.NewDust. */
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 135, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 103 || proj->type == 278) {
        /* Projectile.cs 13324-13337. */
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, proj->type == 103 ? 75 : 169, 0.0f, 0.0f, 100, 0, 0,
                             0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 2, proj->type == 103 ? 13327u : 13334u) == 0) {
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, proj->type == 103 ? 2.0f : 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 4) {
        /* Projectile.cs 13339-13342. */
        if (tr_rng_next_max(&sim->main_rand, 5, 13340u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 14, 0.0f, 0.0f, 150, 0, 0, 0, 0, 1.1f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 5) {
        /* Projectile.cs 13343-13357. */
        int32_t pick = tr_rng_next_max(&sim->main_rand, 3, 13344u);
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, pick == 0 ? 15 : pick == 1 ? 57 : 58,
                             proj->velocity.x * 0.5f, proj->velocity.y * 0.5f, 150, 0, 0, 0, 0,
                             1.2f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = projectile_damage(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->type == 434 && proj->local_ai[0] == 0.0f && proj->num_updates == 0) {
        /* Projectile.cs 13361-13366. */
        proj->extra_updates = 1;
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        proj->local_ai[0] = 1.0f;
        proj->local_ai[1] = 0.9999f;
        proj->net_update = 1;
    }

    if (sim->world.net_mode != 1
        && (proj->type == 99 || proj->type == 1013 || proj->type == 655
            || proj->type == 727 || proj->type == 1014 || proj->type == 1021)) {
        tr_vec2_t pos;
        tr_vec2_t oldp;
        /* Projectile.cs 13369. objType 3. Plate hits fail closed. */
        pos.x = proj->position.x;
        pos.y = proj->position.y;
        oldp.x = proj->old_position.x;
        oldp.y = proj->old_position.y;
        rc = switch_tiles_proj(sim, pos, proj->width, proj->height, oldp, 3);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj_type_ok(proj->type)) {
        int32_t mode = tr_proj_sets_trailing_mode(proj->type);
        if (mode == 0) {
            int32_t ti;
            tr_tick_vec2_t saved_pos9;
            /* Projectile.cs 13372-13377. oldPos.Length is TrailCacheLength.
             * Style 174 extra slots live past the typed bind cap of 10. */
            saved_pos9 = proj->old_pos[9];
            for (ti = 9; ti > 0; ti--)
                proj->old_pos[ti] = proj->old_pos[ti - 1];
            proj->old_pos[0] = proj->position;
            if (tr_projectile_style174_supported_type(proj->type)) {
                rc = shift_extra_trail(sim, slot, saved_pos9, proj->old_rot[9],
                                       proj->old_sprite_direction[9]);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (tr_proj_sets_trail_cache_length(proj->type) > 10) {
                /* oldPos only (Thunder Staff 731 and golf balls 721/739-752
                 * are 20 long). */
                s_trail_pos_only = 1;
                rc = shift_extra_trail(sim, slot, saved_pos9, 0.0f, 0);
                s_trail_pos_only = 0;
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (mode == 2) {
            int32_t ti;
            tr_tick_vec2_t saved_pos9;
            float saved_rot9;
            int32_t saved_dir9;
            /* Projectile.cs 13405-13414. Bind cap is 10; extra TrailCacheLength
             * slots (type 715 is 20) stay in the checkpoint tree. */
            saved_pos9 = proj->old_pos[9];
            saved_rot9 = proj->old_rot[9];
            saved_dir9 = proj->old_sprite_direction[9];
            for (ti = 9; ti > 0; ti--) {
                proj->old_pos[ti] = proj->old_pos[ti - 1];
                proj->old_rot[ti] = proj->old_rot[ti - 1];
                proj->old_sprite_direction[ti] = proj->old_sprite_direction[ti - 1];
            }
            proj->old_pos[0] = proj->position;
            proj->old_rot[0] = proj->rotation;
            proj->old_sprite_direction[0] = proj->sprite_direction;
            rc = shift_extra_trail(sim, slot, saved_pos9, saved_rot9, saved_dir9);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (mode == 3) {
            int32_t ti;
            int32_t n32;
            float amount;
            tr_tick_vec2_t saved_p9;
            float saved_r9;
            int32_t saved_d9;
            /* Projectile.cs 13416-13437. Bind cap is 10; extra TrailCacheLength
             * slots stay zero in the checkpoint prefix-truncated copy. */
            saved_p9 = proj->old_pos[9];
            saved_r9 = proj->old_rot[9];
            saved_d9 = proj->old_sprite_direction[9];
            for (ti = 9; ti > 0; ti--) {
                proj->old_pos[ti] = proj->old_pos[ti - 1];
                proj->old_rot[ti] = proj->old_rot[ti - 1];
                proj->old_sprite_direction[ti] = proj->old_sprite_direction[ti - 1];
            }
            proj->old_pos[0] = proj->position;
            proj->old_rot[0] = proj->rotation;
            proj->old_sprite_direction[0] = proj->sprite_direction;
            /* Slots past the bound 10 (193's 60, 1001's 12) shift in the
             * checkpoint array. */
            if (tr_projectile_style193_supported_type(proj->type)
                || tr_proj_sets_trail_cache_length(proj->type) > 10) {
                rc = tr_projectile_style193_trail_tail(sim, proj, saved_p9,
                                                       saved_r9, saved_d9);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            amount = 0.65f;
            for (n32 = 9; n32 > 0; n32--) {
                tr_tick_vec2_t a;
                tr_tick_vec2_t b;
                tr_tick_vec2_t d;
                float len;
                if (proj->old_pos[n32].x == 0.0f && proj->old_pos[n32].y == 0.0f)
                    continue;
                a = proj->old_pos[n32];
                b = proj->old_pos[n32 - 1];
                d.x = a.x - b.x;
                d.y = a.y - b.y;
                len = vec_len(d);
                if (len > 2.0f) {
                    proj->old_pos[n32].x = a.x + (b.x - a.x) * amount;
                    proj->old_pos[n32].y = a.y + (b.y - a.y) * amount;
                }
                d.x = b.x - proj->old_pos[n32].x;
                d.y = b.y - proj->old_pos[n32].y;
                if (d.x == 0.0f && d.y == 0.0f) {
                    proj->old_rot[n32] = 0.0f;
                } else {
                    len = vec_len(d);
                    if (len == 0.0f || len != len)
                        proj->old_rot[n32] = 0.0f;
                    else
                        proj->old_rot[n32] = (float)atan2((double)(d.y * (1.0f / len)),
                                                          (double)(d.x * (1.0f / len)));
                }
            }
        } else if (mode == 4) {
            int32_t ti;
            tr_tick_vec2_t delta;
            int32_t owner;
            /* Projectile.cs 13439-13451. Bind cap is 10; extra TrailCacheLength
             * slots stay in the checkpoint tree and rotate in place. */
            rc = shift_extra_proj_trail(sim, slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = link_extra_proj_trail_from_sim(sim, slot, proj);
            if (rc != TR_TICK_OK)
                return rc;
            delta.x = 0.0f;
            delta.y = 0.0f;
            owner = proj->owner;
            if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
                delta.x = sim->players[owner].position.x
                    - sim->players[owner].old_position.x;
                delta.y = sim->players[owner].position.y
                    - sim->players[owner].old_position.y;
            }
            if (proj->num_updates == 0) {
                rc = add_extra_proj_trail_pos(sim, slot, delta.x, delta.y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (ti = 9; ti > 0; ti--) {
                proj->old_pos[ti] = proj->old_pos[ti - 1];
                proj->old_rot[ti] = proj->old_rot[ti - 1];
                proj->old_sprite_direction[ti] = proj->old_sprite_direction[ti - 1];
                if (proj->num_updates == 0
                    && (proj->old_pos[ti].x != 0.0f
                        || proj->old_pos[ti].y != 0.0f)) {
                    proj->old_pos[ti].x += delta.x;
                    proj->old_pos[ti].y += delta.y;
                }
            }
            proj->old_pos[0] = proj->position;
            proj->old_rot[0] = proj->rotation;
            proj->old_sprite_direction[0] = proj->sprite_direction;
        } else if (mode == 1) {
            int32_t ti;
            /* Projectile.cs 13379-13403. Shift when frameCounter==0 or
             * oldPos[0] is zero. Types 466/580 drop a dust (critters lane). */
            if (proj->frame_counter == 0
                || (proj->old_pos[0].x == 0.0f && proj->old_pos[0].y == 0.0f)) {
                tr_tick_vec2_t saved_pos9 = proj->old_pos[9];
                for (ti = 9; ti > 0; ti--)
                    proj->old_pos[ti] = proj->old_pos[ti - 1];
                proj->old_pos[0] = proj->position;
                /* oldPos only; the tail past the bind cap of 10 (type 466 is
                 * 20) lives in the checkpoint tree (critters lane). */
                s_trail_pos_only = 1;
                rc = shift_extra_trail(sim, slot, saved_pos9, 0.0f, 0);
                s_trail_pos_only = 0;
                if (rc != TR_TICK_OK)
                    return rc;
                if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f
                    && (proj->type == 466 || proj->type == 580)) {
                    rc = tr_projectile_ai_style_088_trailing_mode1_dust(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        } else if (mode == 5) {
            int32_t ti;
            tr_tick_vec2_t saved_pos9 = proj->old_pos[9];
            float saved_rot9 = proj->old_rot[9];
            int32_t saved_dir9 = proj->old_sprite_direction[9];
            /* Projectile.cs 13453-13462. Light Disc 106 has TrailCacheLength
             * 15; the tail past the bind cap of 10 shifts in the checkpoint. */
            for (ti = 9; ti > 0; ti--) {
                proj->old_pos[ti] = proj->old_pos[ti - 1];
                proj->old_rot[ti] = proj->old_rot[ti - 1];
                proj->old_sprite_direction[ti] = proj->old_sprite_direction[ti - 1];
            }
            proj->old_pos[0] = proj->position;
            proj->old_rot[0] = vec_to_rotation(proj->velocity);
            proj->old_sprite_direction[0] = proj->sprite_direction;
            rc = shift_extra_trail(sim, slot, saved_pos9, saved_rot9, saved_dir9);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj_type_ok(proj->type) && tr_proj_sets_is_add2_turret(proj->type)
        && sim->world.dd2_event_ongoing)
        proj->time_left++;

    proj->time_left--;
    if (proj->time_left <= 0) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->penetrate == 0) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (!proj->active || proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    if (proj->net_update2)
        proj->net_update = 1;
    if (!proj->active)
        proj->net_spam = 0;
    if (proj->net_update) {
        if (proj->net_spam < 60) {
            proj->net_spam += 5;
            /* NetMessage.SendData is net-only. */
            proj->net_update2 = 0;
        } else {
            proj->net_update2 = 1;
        }
    }
    if (proj->net_spam > 0)
        proj->net_spam--;
    (void)slot;
    return TR_TICK_OK;
}

static int update_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t slot)
{
    int rc;

    /* Projectile.Update. Projectile.cs 12986-13500. */
    if (!proj->active)
        return TR_TICK_OK;

    if (sim->world.net_mode == 1 && proj_type_ok(proj->type)
        && (tr_proj_sets_is_agolf_ball(proj->type) || proj->type == 820)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client golf section load Projectile.cs 12991");
    }

    proj->num_updates = proj->extra_updates;
    while (proj->num_updates >= 0) {
        tr_tick_vec2_t wet_velocity;
        int j;
        proj->num_updates--;
        if (proj->type == 640 && proj->ai[1] > 0.0f) {
            /* Projectile.cs 13001-13003. Skip the rest of this extra update. */
            proj->ai[1] -= 1.0f;
            continue;
        }

        if (proj->position.x <= sim->world.left_world
            || proj->position.x + (float)proj->width >= sim->world.right_world
            || proj->position.y <= sim->world.top_world
            || proj->position.y + (float)proj->height >= sim->world.bottom_world) {
            proj->active = 0;
            return TR_TICK_OK;
        }

        if (!proj->no_enchantment_visuals) {
            rc = update_enchantment_visuals(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            /* ignoreErrors catch rebuilt the slot; Update does not continue. */
            if (!proj->active && proj->type == 0)
                return TR_TICK_OK;
        }

        if (proj->minion || proj->sentry) {
            tr_tick_player_t *owner_pl;
            int32_t owner;
            /* Projectile.cs 13016-13026. DamageType is a TML class and is
             * null after GetUninitializedObject restore; the step harness
             * assigns DamageClass.Default (sim->proj_damage_class 0). */
            size_t k = (size_t)(proj - sim->projectiles);
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "minion damage owner=%d Projectile.cs 13018",
                                        (int)owner);
            owner_pl = &sim->players[owner];
            proj->damage = tr_f32_to_i32(tr_player_total_damage_apply(
                sim, owner_pl, sim->proj_damage_class[k], (float)proj->original_damage));
            proj->crit = tr_f32_to_i32((float)sim->proj_original_crit[k]
                                       + tr_player_total_crit_chance(
                                           sim, owner_pl, sim->proj_damage_class[k])
                                       + 5.0e-6f);
            proj->armor_penetration = tr_f32_to_i32((float)sim->proj_original_armor_pen[k]
                                                    + tr_player_total_armor_pen(
                                                        sim, owner_pl, sim->proj_damage_class[k])
                                                    + 5.0e-6f);
        }

        if (proj->minion && proj->num_updates == -1 && proj->type != 625
            && proj->type != 628) {
            tr_tick_player_t *owner_pl;
            int32_t owner;
            /* Projectile.cs 13028-13050. */
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "minion slots owner=%d Projectile.cs 13029",
                                        (int)owner);
            owner_pl = &sim->players[owner];
            proj->minion_pos = owner_pl->num_minions;
            if (owner_pl->slots_minions + proj->minion_slots
                    > (float)owner_pl->max_minions
                && owner == sim->world.my_player) {
                if (proj->type == 627 || proj->type == 626) {
                    /* Projectile.cs 13031-13042. Relink the dragon chain. */
                    int32_t by_uuid;
                    int32_t next;
                    by_uuid = get_by_uuid(sim, owner,
                                          tr_f32_to_i32(proj->ai[0]));
                    if (by_uuid != -1) {
                        if (sim->projectiles[by_uuid].type != 625)
                            sim->projectiles[by_uuid].local_ai[1]
                                = proj->local_ai[1];
                        next = tr_f32_to_i32(proj->local_ai[1]);
                        if (next >= 0 && next < TR_PROJ_MAX
                            && next < sim->projectile_count) {
                            sim->projectiles[next].ai[0] = proj->ai[0];
                            sim->projectiles[next].ai[1] = 1.0f;
                            sim->projectiles[next].net_update = 1;
                        }
                    }
                }
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                owner_pl->num_minions++;
                owner_pl->slots_minions += proj->minion_slots;
            }
        }

        {
            float num3 = 1.0f + (proj->velocity.x < 0.0f ? -proj->velocity.x
                                                         : proj->velocity.x) / 3.0f;
            if (proj->gfx_off_y > 0.0f) {
                proj->gfx_off_y -= num3 * proj->step_speed;
                if (proj->gfx_off_y < 0.0f)
                    proj->gfx_off_y = 0.0f;
            } else if (proj->gfx_off_y < 0.0f) {
                proj->gfx_off_y += num3 * proj->step_speed;
                if (proj->gfx_off_y > 0.0f)
                    proj->gfx_off_y = 0.0f;
            }
            if (proj->gfx_off_y > 16.0f)
                proj->gfx_off_y = 16.0f;
            if (proj->gfx_off_y < -16.0f)
                proj->gfx_off_y = -16.0f;
        }

        wet_velocity = proj->velocity;
        proj->old_velocity = proj->velocity;
        proj->who_am_i = slot;
        if (proj->sound_delay > 0)
            proj->sound_delay--;
        proj->net_update = 0;
        for (j = 0; j < 255; j++) {
            if (proj->player_immune[j] > 0)
                proj->player_immune[j]--;
        }
        if (proj->uses_local_npc_immunity) {
            int k;
            for (k = 0; k < 200; k++) {
                if (proj->local_npc_immunity[k] > 0)
                    proj->local_npc_immunity[k]--;
            }
        }

        rc = projectile_ai(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        /* An AI that threw under Main.ignoreErrors left the slot as
         * new Projectile(); the rest of Update never ran (Main.cs 15381). */
        if (!proj->active && proj->type == 0)
            return TR_TICK_OK;

        {
            int stop_update = 0;
            rc = post_ai(sim, proj, wet_velocity, slot, &stop_update);
            if (rc != TR_TICK_OK)
                return rc;
            if (stop_update)
                return TR_TICK_OK;
        }
    }
    proj->net_update = 0;
    return TR_TICK_OK;
}

int tr_tick_phase_projectile(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_projectile_t *proj;
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "projectile phase has no sim");
    if (slot < 0 || slot >= TR_PROJ_MAX)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "projectile slot %d", (int)slot);
    if (slot >= sim->projectile_count)
        return TR_TICK_OK;
    proj = &sim->projectiles[slot];
    /* LuminiteTickPhases.cs 283-284: headless skips inactive slots. */
    if (!proj->active)
        return TR_TICK_OK;
    return update_one(sim, proj, slot);
}
