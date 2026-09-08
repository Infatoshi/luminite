/* Exact port of Projectile.VanillaAI aiStyle 124 (FloatInFrontPet).
 * Oracle: Projectile.cs 27382-27937 inline body. Census ai_styles.json
 * projectile style=124.
 *
 * Supported types: 650 Suspicious Tentacle, 882 Eye of Cthulhu, 888 Twins,
 * 895 Empress, 896 Pumpking, 898 Ice Queen, 957 Glommer. Unknown types fail
 * closed. Lighting.AddLight / PlotTileLine return under TerraRL_Headless
 * before work. Dust.NewDust screen-culls before RNG; culled writes land on
 * Main.dust[6000]. SoundEngine is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_STYLE124_SLOPE_SHIFT = 25
};

#define TR_STYLE124_SLOPE_MASK UINT32_C(0x0e000000)

static const int32_t k_style124_types[] = {
    650, 882, 888, 895, 896, 898, 957
};

int tr_projectile_style124_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style124_types) / sizeof(k_style124_types[0]); i++) {
        if (k_style124_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    return (float)3.14159265358979323846;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_sub(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t o;
    o.x = a.x - b.x;
    o.y = a.y - b.y;
    return o;
}

static tr_tick_vec2_t vec_add(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t o;
    o.x = a.x + b.x;
    o.y = a.y + b.y;
    return o;
}

static tr_tick_vec2_t vec_scale(tr_tick_vec2_t v, float s)
{
    tr_tick_vec2_t o;
    o.x = v.x * s;
    o.y = v.y * s;
    return o;
}

static int vec_eq(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return a.x == b.x && a.y == b.y;
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    tr_tick_vec2_t o;
    o.x = a.x + (b.x - a.x) * t;
    o.y = a.y + (b.y - a.y) * t;
    return o;
}

static float vec_to_rot(tr_tick_vec2_t v)
{
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t rot_to_vec(float a)
{
    tr_tick_vec2_t o;
    o.x = (float)cos((double)a);
    o.y = (float)sin((double)a);
    return o;
}

static int32_t fsign(float x)
{
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
}

static float clampf(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static void set_entity_center(tr_tick_vec2_t *pos, int32_t w, int32_t h,
                              tr_tick_vec2_t c)
{
    pos->x = c.x - (float)(w / 2);
    pos->y = c.y - (float)(h / 2);
}

/* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter is 0
 * without a mount or stool. */
static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + 21.0f;
    return c;
}

static int32_t proj_frames(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 1022)
        return 0;
    return sim->world.proj_frames[type];
}

static int32_t owned_count(const tr_tick_player_t *pl, int32_t type)
{
    if (type < 0 || type >= 1022)
        return 0;
    return pl->owned_projectile_counts[type];
}

static int pet_flag(const tr_tick_player_t *pl, int32_t type)
{
    switch (type) {
    case 650:
        return pl->suspiciouslooking_tentacle != 0;
    case 882:
        return pl->pet_flag_eye_of_cthulhu_pet != 0;
    case 888:
        return pl->pet_flag_twins_pet != 0;
    case 895:
        return pl->pet_flag_fairy_queen_pet != 0;
    case 896:
        return pl->pet_flag_pumpking_pet != 0;
    case 898:
        return pl->pet_flag_ice_queen_pet != 0;
    case 957:
        return pl->pet_flag_glommer_pet != 0;
    default:
        return 0;
    }
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_xy_on_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(x);
    vy = tr_f32_to_i32(y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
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

static tr_ck_value_t *dummy_dust(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim || !sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
        return NULL;
    if (arr->n < 6001)
        return NULL;
    return &arr->u.seq.items[6000];
}

static void dust_set_no_gravity(tr_ck_value_t *obj)
{
    tr_ck_value_t *ng;
    if (!obj)
        return;
    ng = ck_obj_field(obj, "noGravity");
    if (ng && ng->kind == TR_CK_KIND_BOOL)
        ng->b = 1u;
}

static void dust_set_fade_in(tr_ck_value_t *obj, float v)
{
    tr_ck_value_t *f;
    if (!obj)
        return;
    f = ck_obj_field(obj, "fadeIn");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void dust_mul_vel(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= s;
        vel->u.vec2.y *= s;
    }
}

static int require_culled_dust_xy(tr_tick_sim_t *sim, float x, float y,
                                  int32_t line)
{
    if (dust_xy_on_screen(sim, x, y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 124 Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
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

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int16_t tile_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

static int16_t tile_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static uint32_t tile_bits(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].bits;
}

static int platform_proper_top(int16_t frame_x)
{
    /* WorldGen.PlatformProperTopFrame WorldGen.cs 59899. */
    int num = (int)frame_x / 18;
    if ((num < 0 || num > 7) && (num < 12 || num > 16)) {
        if (num >= 25)
            return num <= 26;
        return 0;
    }
    return 1;
}

static int is_tile_spelunkable(const tr_tick_sim_t *sim, const tr_world_t *w,
                               int32_t x, int32_t y)
{
    uint16_t t;
    int16_t fx;
    int16_t fy;

    /* Main.IsTileSpelunkable Main.cs 18698-18713. No mods. */
    t = tile_type_at(w, x, y);
    if (t < 699 && sim->world.tile_spelunker[t])
        return 1;
    fx = tile_frame_x(w, x, y);
    fy = tile_frame_y(w, x, y);
    if (t == 185 && fy == 18 && fx >= 576 && fx <= 882)
        return 1;
    if (t == 186 && fx >= 864 && fx <= 1170)
        return 1;
    return 0;
}

static int solid_allow_bottom(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t;
    uint32_t bits;
    int slope;
    int top_slope;

    /* WorldGen.SolidTileAllowBottomSlope WorldGen.cs 51968-51981. Catch is
     * false. In-array tiles are never null. */
    if (!tile_in_world(w, x, y))
        return 0;
    bits = tile_bits(w, x, y);
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = tile_type_at(w, x, y);
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t] && !sim->world.tile_solid_top[t])
        return 0;
    slope = (int)((bits & TR_STYLE124_SLOPE_MASK) >> TR_STYLE124_SLOPE_SHIFT);
    top_slope = (slope == 1 || slope == 2);
    if (top_slope) {
        if (!(tr_tile_sets_platforms((int32_t)t) && platform_proper_top(tile_frame_x(w, x, y))))
            return 0;
    }
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static void blend_rotation(tr_tick_projectile_t *proj, float target)
{
    float pi = k_pi();
    float n = 12.0f;
    if (fabsf(proj->rotation - target) >= pi) {
        if (target < proj->rotation)
            proj->rotation -= pi * 2.0f;
        else
            proj->rotation += pi * 2.0f;
    }
    proj->rotation = (proj->rotation * (n - 1.0f) + target) / n;
}

static void damp_rotation(tr_tick_projectile_t *proj)
{
    float pi = k_pi();
    if (proj->rotation > pi)
        proj->rotation -= pi * 2.0f;
    if (proj->rotation > -0.005f && proj->rotation < 0.005f)
        proj->rotation = 0.0f;
    else
        proj->rotation *= 0.96f;
}

static int anim_fast(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t frames;
    tr_tick_vec2_t pos;
    float target;

    frames = proj_frames(sim, proj->type);
    if (proj->type == 650) {
        /* Projectile.cs 27506-27521. */
        target = vec_to_rot(proj->velocity) + k_pi() / 2.0f;
        blend_rotation(proj, target);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= frames)
                proj->frame = 0;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 882) {
        /* Projectile.cs 27523-27535. */
        proj->rotation = proj->velocity.x * 0.125f;
        proj->frame_counter += 1;
        if (proj->frame_counter >= 3) {
            proj->frame_counter = 0;
            if (proj->frame < 6) {
                proj->frame = 6;
            } else {
                proj->frame += 1;
                if (proj->frame > 15)
                    proj->frame = 10;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 888) {
        /* Projectile.cs 27537-27558. */
        target = vec_to_rot(proj->velocity) + k_pi() / 2.0f;
        blend_rotation(proj, target);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 3) {
            proj->frame_counter = 0;
            if (proj->frame < 6) {
                proj->frame = 6;
            } else {
                proj->frame += 1;
                if (proj->frame > 17)
                    proj->frame = 6;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 895) {
        /* Projectile.cs 27560-27581. */
        target = proj->velocity.x * 0.1f;
        blend_rotation(proj, target);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 3) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= frames)
                proj->frame = 0;
        }
        if (proj->frame_counter == 0) {
            pos = proj->position;
            rc = require_culled_dust_xy(sim, pos.x, pos.y, 27579);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dummy_dust(sim));
        }
        return TR_TICK_OK;
    }
    if (proj->type == 896) {
        /* Projectile.cs 27583-27604. */
        target = vec_to_rot(proj->velocity) + k_pi() / 2.0f;
        blend_rotation(proj, target);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            if (proj->frame < 8) {
                proj->frame = 8;
            } else {
                proj->frame += 1;
                if (proj->frame >= frames)
                    proj->frame = 8;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 898) {
        /* Projectile.cs 27606-27627. */
        target = proj->velocity.x * 0.1f;
        blend_rotation(proj, target);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 3) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= frames)
                proj->frame = 0;
        }
        if (proj->frame_counter == 0) {
            pos = proj->position;
            rc = require_culled_dust_xy(sim, pos.x, pos.y, 27625);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dummy_dust(sim));
        }
        return TR_TICK_OK;
    }
    if (proj->type == 957) {
        /* Projectile.cs 27629-27645. */
        target = proj->velocity.x * 0.05f;
        blend_rotation(proj, target);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= frames * 2)
                proj->frame = 0;
        }
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int anim_slow_glommer(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t frames;
    int32_t num982;
    int32_t num983;
    int32_t num984;
    int32_t num985;
    int32_t num986;
    int32_t num987;
    int flag65;
    int flag66;
    tr_tick_vec2_t c;

    /* Projectile.cs 27739-27817. PlaySound skipped under Main.dedServ. */
    frames = proj_frames(sim, proj->type);
    num982 = frames;
    damp_rotation(proj);
    if (vec_len(proj->velocity) <= 0.01f) {
        flag65 = 1;
        c = entity_center(proj->position, proj->width, proj->height);
        num983 = tr_f32_to_i32(c.x) / 16;
        num984 = tr_f32_to_i32(c.y) / 16;
        num985 = 4;
        for (num986 = 0; num986 < num985 + 1; num986++) {
            if (num983 < 0 || num983 >= sim->world.max_tiles_x
                || num984 < 0 || num984 >= sim->world.max_tiles_y) {
                flag65 = 0;
                break;
            }
            flag66 = solid_allow_bottom(sim, num983, num984);
            if ((num986 == num985 && !flag66) || (num986 < num985 && flag66)) {
                flag65 = 0;
                break;
            }
            num984 += 1;
        }
        if (flag65) {
            proj->local_ai[0] -= 1.0f;
            if (proj->local_ai[0] <= 0.0f) {
                proj->local_ai[0] = 0.0f;
                if (proj->frame < num982 * 2)
                    proj->frame = num982 * 2;
                num987 = 3;
                if (proj->frame <= 30 && proj->frame <= 33)
                    num987 = 2;
                proj->frame_counter += 1;
                if (proj->frame_counter >= num987) {
                    proj->frame_counter = 0;
                    proj->frame += 1;
                    if (proj->frame >= num982 * 3) {
                        proj->local_ai[0] = (float)(200 + tr_rng_next_max(&sim->main_rand, 150, 27784u));
                        proj->frame = 0;
                    }
                }
            } else {
                proj->frame_counter += 1;
                if (proj->frame_counter >= 4) {
                    proj->frame_counter = 0;
                    proj->frame += 1;
                    if (proj->frame >= num982 * 2)
                        proj->frame = 0;
                }
            }
        } else {
            proj->local_ai[0] = 300.0f;
            proj->frame_counter += 1;
            if (proj->frame_counter >= 4) {
                proj->frame_counter = 0;
                proj->frame += 1;
                if (proj->frame >= num982 * 2)
                    proj->frame = 0;
            }
        }
    } else {
        proj->local_ai[0] = 300.0f;
        proj->frame_counter += 1;
        if (proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= num982 * 2)
                proj->frame = 0;
        }
    }
    return TR_TICK_OK;
}

static int anim_slow(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t frames;

    frames = proj_frames(sim, proj->type);
    if (proj->type == 650) {
        /* Projectile.cs 27648-27661. */
        damp_rotation(proj);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 6) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= frames)
                proj->frame = 0;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 882) {
        /* Projectile.cs 27663-27670. */
        proj->rotation = proj->velocity.x * 0.125f;
        proj->frame_counter += 1;
        if (proj->frame_counter >= 5) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame == 6 || proj->frame >= frames)
                proj->frame = 0;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 888) {
        /* Projectile.cs 27672-27686. */
        damp_rotation(proj);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 5) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame == 6 || proj->frame >= 18)
                proj->frame = 0;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 895) {
        /* Projectile.cs 27688-27702. */
        damp_rotation(proj);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 5) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= frames)
                proj->frame = 0;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 896) {
        /* Projectile.cs 27704-27720. */
        damp_rotation(proj);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 5) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame == 8 || proj->frame >= frames) {
                proj->frame = 0;
                if (tr_rng_next_max(&sim->main_rand, 15, 27718u) == 0)
                    proj->frame = 8;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 898) {
        /* Projectile.cs 27723-27737. */
        damp_rotation(proj);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 5) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= frames)
                proj->frame = 0;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 957)
        return anim_slow_glommer(sim, proj);
    return TR_TICK_OK;
}

static int tentacle_spelunk(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            const tr_tick_player_t *pl)
{
    const tr_world_t *w;
    tr_tick_vec2_t pc;
    tr_tick_vec2_t cc;
    tr_tick_vec2_t d;
    int32_t num988;
    int32_t num989;
    float num990;
    int32_t num991;
    int32_t num992;
    int32_t num993;
    int32_t num994;
    int32_t num995;
    int32_t num996;
    float num997;
    int rc;
    tr_tick_vec2_t tile_delta;
    tr_tick_vec2_t tile_center;

    /* Projectile.cs 27825-27857. Next(15) always. The 17-tile scan only
     * runs on 0, and each cell draws Next(8) before the spelunker test. */
    if (tr_rng_next_max(&sim->main_rand, 15, 27825u) != 0)
        return TR_TICK_OK;
    num988 = -1;
    num989 = -1;
    num990 = -1.0f;
    num991 = 17;
    pc = entity_center(pl->position, pl->width, pl->height);
    cc = entity_center(proj->position, proj->width, proj->height);
    d = vec_sub(cc, pc);
    if (vec_len(d) >= (float)sim->world.screen_width)
        return TR_TICK_OK;
    w = &sim->ck->world;
    num992 = tr_f32_to_i32(cc.x) / 16;
    num993 = tr_f32_to_i32(cc.y) / 16;
    num992 = clampi(num992, num991 + 1, sim->world.max_tiles_x - num991 - 1);
    num993 = clampi(num993, num991 + 1, sim->world.max_tiles_y - num991 - 1);
    for (num994 = num992 - num991; num994 <= num992 + num991; num994++) {
        for (num995 = num993 - num991; num995 <= num993 + num991; num995++) {
            num996 = tr_rng_next_max(&sim->main_rand, 8, 27837u);
            tile_delta.x = (float)(num992 - num994);
            tile_delta.y = (float)(num993 - num995);
            if (num996 < 4 && vec_len(tile_delta) < (float)num991
                && tile_in_world(w, num994, num995)
                && tile_active(w, num994, num995)
                && is_tile_spelunkable(sim, w, num994, num995)) {
                tile_center.x = (float)(num994 * 16 + 8);
                tile_center.y = (float)(num995 * 16 + 8);
                num997 = vec_len(vec_sub(cc, tile_center));
                if (num997 < num990 || num990 == -1.0f) {
                    num990 = num997;
                    num988 = num994;
                    num989 = num995;
                    proj->ai[0] = 1.0f;
                    proj->ai[1] = vec_to_rot(vec_sub(tile_center, cc));
                }
                if (num996 < 2) {
                    rc = require_culled_dust_xy(sim, (float)(num994 * 16),
                                                (float)(num995 * 16), 27849);
                    if (rc != TR_TICK_OK)
                        return rc;
                    dust_set_fade_in(dummy_dust(sim), 0.75f);
                    dust_mul_vel(dummy_dust(sim), 0.1f);
                }
            }
        }
    }
    (void)num988;
    (void)num989;
    return TR_TICK_OK;
}

static int tentacle_look(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         const tr_tick_player_t *pl)
{
    float f3;
    float num999;
    float num1000;
    float maxv;
    float num1001;
    int num1002;
    float amount2;
    int flag67;
    int32_t num1003;
    int32_t num1004;
    float num1005;
    float num1006;
    int32_t i;
    float num1008;
    tr_tick_vec2_t cc;
    tr_tick_vec2_t nc;
    tr_tick_vec2_t value19;
    tr_tick_vec2_t dust_pos;
    int rc;
    const tr_tick_npc_t *npc;

    /* Projectile.cs 27860-27936. */
    cc = entity_center(proj->position, proj->width, proj->height);
    f3 = fmodf(proj->local_ai[0], k_pi() * 2.0f) - k_pi();
    num999 = (float)remainder((double)proj->local_ai[1], 1.0);
    if (num999 < 0.0f)
        num999 += 1.0f;
    num1000 = (float)floor((double)proj->local_ai[1]);
    maxv = 0.999f;
    num1001 = 0.0f;
    num1002 = 0;
    amount2 = 0.1f;
    flag67 = vec_len(pl->velocity) > 3.0f;
    num1003 = -1;
    num1004 = -1;
    num1005 = 300.0f;
    num1006 = 500.0f;
    for (i = 0; i < 200; i++) {
        if (i >= sim->npc_count)
            break;
        npc = &sim->npcs[i];
        if (!npc->active || !npc->chaseable || npc->dont_take_damage || npc->immortal)
            continue;
        nc = entity_center(npc->position, npc->width, npc->height);
        num1008 = vec_len(vec_sub(cc, nc));
        if (npc->friendly || npc->life_max <= 5) {
            if (num1008 < num1005 && !flag67) {
                num1005 = num1008;
                num1004 = i;
            }
        } else if (num1008 < num1006) {
            num1006 = num1008;
            num1003 = i;
        }
    }
    if (flag67) {
        num1001 = vec_to_rot(vec_sub(vec_add(cc, pl->velocity), cc));
        num1002 = 1;
        num999 = clampf(num999 + 0.05f, 0.0f, maxv);
        num1000 += (float)fsign(-10.0f - num1000);
    } else if (num1003 != -1) {
        npc = &sim->npcs[num1003];
        nc = entity_center(npc->position, npc->width, npc->height);
        num1001 = vec_to_rot(vec_sub(nc, cc));
        num1002 = 2;
        num999 = clampf(num999 + 0.05f, 0.0f, maxv);
        num1000 += (float)fsign(-12.0f - num1000);
    } else if (num1004 != -1) {
        npc = &sim->npcs[num1004];
        nc = entity_center(npc->position, npc->width, npc->height);
        num1001 = vec_to_rot(vec_sub(nc, cc));
        num1002 = 3;
        num999 = clampf(num999 + 0.05f, 0.0f, maxv);
        num1000 += (float)fsign(6.0f - num1000);
    } else if (proj->ai[0] > 0.0f) {
        num1001 = proj->ai[1];
        num999 = clampf(num999 + (float)fsign(0.75f - num999) * 0.05f, 0.0f, maxv);
        num1002 = 4;
        num1000 += (float)fsign(10.0f - num1000);
        if (tr_rng_next_max(&sim->main_rand, 10, 27919u) == 0) {
            dust_pos = vec_sub(vec_add(cc, vec_scale(rot_to_vec(f3), 6.0f * num999)),
                               (tr_tick_vec2_t){4.0f, 4.0f});
            rc = require_culled_dust_xy(sim, dust_pos.x, dust_pos.y, 27920);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_fade_in(dummy_dust(sim), 0.75f);
            dust_mul_vel(dummy_dust(sim), 0.1f);
        }
    } else {
        num1001 = (pl->direction == 1) ? 0.0f : 3.1416028f;
        num999 = clampf(num999 + (float)fsign(0.75f - num999) * 0.05f, 0.0f, maxv);
        num1000 += (float)fsign(0.0f - num1000);
        amount2 = 0.12f;
    }
    value19 = rot_to_vec(num1001);
    num1001 = vec_to_rot(vec_lerp(rot_to_vec(f3), value19, amount2));
    proj->local_ai[0] = num1001 + (float)num1002 * (k_pi() * 2.0f) + k_pi();
    proj->local_ai[1] = num1000 + num999;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_124(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int flag64;
    int32_t num965;
    float num964;
    float y7;
    tr_tick_vec2_t vector158;
    tr_tick_vec2_t vector159;
    tr_tick_vec2_t vector160;
    tr_tick_vec2_t pc;
    tr_tick_vec2_t cc;
    float num966;
    float num967;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 124 has no sim");
    if (!tr_projectile_style124_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 124 type=%d Projectile.cs 27382",
                                (int)proj->type);
    }

    flag64 = (proj->type == 650);
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 124 owner=%d Projectile.cs 27385",
                                (int)owner);
    pl = &sim->players[owner];

    /* Projectile.cs 27386-27388. */
    if (pl->dead) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 27391-27410. */
    if (pet_flag(pl, proj->type))
        proj->time_left = 2;

    /* Projectile.cs 27412. */
    proj->direction = pl->direction;
    proj->sprite_direction = pl->direction;

    /* Projectile.cs 27413-27440. PlotTileLine / CastLightOpen is Lighting
     * presentation; TerraRL_Headless AddLight returns before work. */

    /* Projectile.cs 27443-27479. */
    num964 = 30.0f;
    y7 = -20.0f;
    num965 = pl->direction;
    if (proj->type == 882 && owned_count(pl, 650) > 0)
        num965 *= -1;
    if (proj->type == 888) {
        num964 = 30.0f;
        y7 = -50.0f;
        if (owned_count(pl, 650) > 0)
            y7 = -70.0f;
    }
    if (proj->type == 895) {
        num964 = -36.0f;
        y7 = -50.0f;
    }
    if (proj->type == 896) {
        num964 = 30.0f;
        y7 = -60.0f;
        if (owned_count(pl, 888) > 0)
            num964 = -30.0f;
    }
    if (proj->type == 898) {
        num964 = -30.0f;
        y7 = -50.0f;
        if (owned_count(pl, 895) > 0)
            num964 = 30.0f;
    }
    if (proj->type == 957) {
        num964 = -40.0f;
        y7 = -40.0f;
        if (owned_count(pl, 895) > 0)
            num964 = 40.0f;
    }

    vector158.x = (float)num965 * num964;
    vector158.y = y7;
    vector159 = vec_add(mounted_center(pl), vector158);
    cc = entity_center(proj->position, proj->width, proj->height);
    num966 = vec_len(vec_sub(cc, vector159));
    if (num966 > 1000.0f) {
        pc = entity_center(pl->position, pl->width, pl->height);
        set_entity_center(&proj->position, proj->width, proj->height,
                          vec_add(pc, vector158));
        cc = entity_center(proj->position, proj->width, proj->height);
    }

    vector160 = vec_sub(vector159, cc);
    num967 = 4.0f;
    if (num966 < num967)
        proj->velocity = vec_scale(proj->velocity, 0.25f);
    if (!vec_eq(vector160, (tr_tick_vec2_t){0.0f, 0.0f})) {
        if (vec_len(vector160) < num967)
            proj->velocity = vector160;
        else
            proj->velocity = vec_scale(vector160, 0.1f);
    }

    /* Projectile.cs 27499-27503. */
    if (num966 > 50.0f
        && (proj->type == 895 || proj->type == 898 || proj->type == 957)) {
        proj->direction = 1;
        proj->sprite_direction = 1;
        if (proj->velocity.x < 0.0f) {
            proj->direction = -1;
            proj->sprite_direction = -1;
        }
    }

    if (vec_len(proj->velocity) > 6.0f)
        rc = anim_fast(sim, proj);
    else
        rc = anim_slow(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 27820-27823. The increment is inside the condition. */
    if (flag64 && proj->ai[0] > 0.0f) {
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 60.0f) {
            proj->ai[0] = 0.0f;
            proj->ai[1] = 0.0f;
        }
    }

    if (flag64) {
        rc = tentacle_spelunk(sim, proj, pl);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (!flag64)
        return TR_TICK_OK;
    return tentacle_look(sim, proj, pl);
}
