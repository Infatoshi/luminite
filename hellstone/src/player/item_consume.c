/* Player.ItemCheck consumable arm: potions, food, mana, buff items.
 * Oracle: Player.cs ItemCheck_CheckCanUse 42657, ApplyPotionDelay 42561,
 * ApplyLifeAndOrMana 42612, AddBuff 3711, stack decrement 36142.
 * Dedicated-server netMode 0. ItemCheck entry stays in item_check.c.
 */

#include "terraria/player/player.h"

#include "terraria/npc/npc.h"
#include "terraria/player/fishing.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"
#include "terraria/tick_worldgen.h"
#include "world_update_priv.h"

#include "terraria/world/dust_update.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_BUFF_POTION_SICKNESS = 21,
    TR_BUFF_MANA_SICKNESS = 94,
    TR_ITEM_MUSHROOM = 5,
    TR_ITEM_RESTORATION = 227,
    TR_ITEM_STRANGE_BREW = 3001,
    TR_PLAYER_HURT_COOLDOWNS = 5
};

static int item_is_air(const tr_tick_item_t *it)
{
    /* Item.IsAir Item.cs 875. */
    if (it->type > 0)
        return it->stack <= 0 ? 1 : 0;
    return 1;
}

static int32_t total_use_time(const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalUseTime CombinedHooks.cs 239. multiplier 1. */
    int32_t t;

    t = it->use_time;
    if (t < 1)
        t = 1;
    return t;
}

#include "drink_colors.inc"

static const tr_drink_colors_t *drink_entry(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_drink_colors) / sizeof(k_drink_colors[0]); i++)
        if (k_drink_colors[i].type == type)
            return &k_drink_colors[i];
    return NULL;
}

static int drink_particle_count(int32_t type)
{
    /* ItemID.Sets.DrinkParticleColors[type].Length (ItemID.cs). */
    const tr_drink_colors_t *e = drink_entry(type);
    return e ? e->n : 0;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static int dust_set_pos_vel_fade(tr_ck_value_t *slot, float px, float py,
                                 float vx, float vy)
{
    tr_ck_value_t *p;
    tr_ck_value_t *v;
    tr_ck_value_t *f;

    p = ck_obj_field(slot, "position");
    v = ck_obj_field(slot, "velocity");
    f = ck_obj_field(slot, "fadeIn");
    if (!p || p->kind != TR_CK_KIND_VEC2 || !v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    p->u.vec2.x = px;
    p->u.vec2.y = py;
    v->u.vec2.x = vx;
    v->u.vec2.y = vy;
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = 0.0f;
    return 0;
}

static int exclusive_proj_out(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                              int32_t shoot, int32_t cap, int *flag)
{
    int32_t i;
    int32_t n;
    int32_t count = 0;

    n = sim->projectile_count;
    if (n > 1000)
        n = 1000;
    for (i = 0; i < n; i++) {
        if (sim->projectiles[i].active
            && sim->projectiles[i].owner == sim->world.my_player
            && sim->projectiles[i].type == shoot)
            count++;
    }
    if (count >= cap)
        *flag = 0;
    (void)p;
    return TR_TICK_OK;
}

static int identity_game_mode(const tr_tick_sim_t *sim)
{
    const tr_ck_json_t *id;
    int32_t i;

    /* identity.game_mode is the live Main.GameMode. GameModeData is unbound. */
    if (!sim || !sim->ck || !sim->ck->identity.json)
        return 0;
    id = sim->ck->identity.json;
    if (id->kind != TR_CK_JSON_OBJECT)
        return 0;
    for (i = 0; i < id->count; i++) {
        if (!id->keys[i] || strcmp(id->keys[i], "game_mode") != 0)
            continue;
        if (id->items[i].kind == TR_CK_JSON_I64)
            return (int)id->items[i].i64;
        return 0;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    if (identity_game_mode(sim) >= 1)
        return 1;
    return 0;
}

static int zone_bit(tr_tick_bits_byte_t z, int bit)
{
    return (z.value & (uint8_t)(1u << bit)) != 0;
}

static int wires_tool_mode(void)
{
    /* WiresUI.Settings.ToolMode defaults to Red. WiresUI.cs:23. */
    return 1;
}

static int count_item(const tr_tick_player_t *p, int32_t type, int32_t stop)
{
    int32_t i;
    int32_t num = 0;

    /* Player.CountItem Player.cs 7376. */
    for (i = 0; i != 58; i++) {
        if (p->inventory[i].stack > 0 && p->inventory[i].type == type) {
            num += p->inventory[i].stack;
            if (stop > 0 && num >= stop)
                return num;
        }
    }
    return num;
}

static int required_dd2_crystals(int32_t type)
{
    /* Player.GetRequiredDD2CrystalsToUse Player.cs 35361. */
    switch (type) {
    case 3818:
    case 3819:
    case 3820:
    case 3824:
    case 3825:
    case 3826:
    case 3829:
    case 3830:
    case 3831:
    case 3832:
    case 3833:
    case 3834:
        return 10;
    default:
        return 0;
    }
}

static int check_dd2_crystal_payment(const tr_tick_sim_t *sim,
                                     const tr_tick_player_t *p,
                                     const tr_tick_item_t *it)
{
    int32_t need;

    /* Player.CheckDD2CrystalPaymentLock Player.cs 35352. */
    if (!sim->world.dd2_event_ongoing)
        return 1;
    need = required_dd2_crystals(it->type);
    return count_item(p, 3822, need) >= need ? 1 : 0;
}

static void limit_point(const tr_tick_player_t *p, float *px, float *py)
{
    /* Player.LimitPointToPlayerReachableArea Player.cs 37988. */
    float cx;
    float cy;
    float dx;
    float dy;
    float num;
    float num2;
    float num3;
    float num4;

    cx = p->position.x + (float)p->width / 2.0f;
    cy = p->position.y + (float)p->height / 2.0f;
    dx = *px - cx;
    dy = *py - cy;
    num = dx < 0.0f ? -dx : dx;
    num2 = dy < 0.0f ? -dy : dy;
    num3 = 1.0f;
    if (num > 960.0f) {
        num4 = 960.0f / num;
        if (num3 > num4)
            num3 = num4;
    }
    if (num2 > 600.0f) {
        num4 = 600.0f / num2;
        if (num3 > num4)
            num3 = num4;
    }
    *px = cx + dx * num3;
    *py = cy + dy * num3;
}

int tr_player_solid_tile2(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;

    /* WorldGen.SolidTile2 WorldGen.cs 52131. OOB catch is false. */
    if (!sim->ck || !sim->ck->world_owned)
        return 0;
    w = wu_wc(sim);
    if (!wu_in_array(w, x, y))
        return 0;
    if (!wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    if (!wu_solid(sim, t))
        return 0;
    if (tr_tile_sets_platforms((int32_t)t) && wu_top_slope(w, x, y)) {
        if (wu_half(w, x, y) || wu_inactive(w, x, y))
            return 0;
        return 1;
    }
    if (wu_slope(w, x, y) != 0)
        return 0;
    if (wu_half(w, x, y) || wu_inactive(w, x, y))
        return 0;
    return 1;
}

static int collision_solid_tiles(const tr_tick_sim_t *sim, int32_t start_x,
                                 int32_t end_x, int32_t start_y, int32_t end_y)
{
    const tr_world_t *w;
    int32_t i;
    int32_t j;
    uint16_t t;

    /* Collision.SolidTiles Collision.cs 2472. */
    if (start_x < 0)
        return 1;
    if (end_x >= sim->world.max_tiles_x)
        return 1;
    if (start_y < 0)
        return 1;
    if (end_y >= sim->world.max_tiles_y)
        return 1;
    if (!sim->ck || !sim->ck->world_owned)
        return 0;
    w = wu_wc(sim);
    for (i = start_x; i < end_x + 1; i++) {
        for (j = start_y; j < end_y + 1; j++) {
            if (!wu_in_array(w, i, j))
                return 0;
            if (!wu_active(w, i, j) || wu_inactive(w, i, j))
                continue;
            t = wu_type(w, i, j);
            if (wu_solid(sim, t) && !wu_solid_top(sim, t))
                return 1;
        }
    }
    return 0;
}

static void mouse_world(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                        float *mx, float *my)
{
    /* Main.MouseWorld Main.cs 2703. */
    *mx = (float)sim->world.mouse_x + sim->world.screen_position.x;
    if (p->grav_dir == -1.0f)
        *my = sim->world.screen_position.y + (float)sim->world.screen_height
            - (float)sim->world.mouse_y;
    else
        *my = (float)sim->world.mouse_y + sim->world.screen_position.y;
}

static void find_sentry_resting_spot(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                     int32_t check_proj, int32_t *world_x,
                                     int32_t *world_y)
{
    float px;
    float py;
    int32_t num;
    int32_t i;
    int32_t push_y_up;
    int32_t max_y;

    /* Player.FindSentryRestingSpot Player.cs 43376. flag stays false. */
    mouse_world(sim, p, &px, &py);
    limit_point(p, &px, &py);
    num = tr_f32_to_i32(px) / 16;
    i = tr_f32_to_i32(py) / 16;
    *world_x = num * 16 + 8;
    push_y_up = 41;
    switch (check_proj) {
    case 663:
        *world_x += p->direction;
        break;
    case 665:
        push_y_up += 2;
        break;
    case 667:
        push_y_up += 3;
        break;
    case 677:
    case 678:
        *world_x += p->direction;
        break;
    case 691:
    case 692:
    case 693:
        push_y_up = 20;
        *world_x += p->direction;
        push_y_up += 2;
        break;
    default:
        break;
    }
    max_y = sim->world.max_tiles_y - 10;
    while (i < max_y && !tr_player_solid_tile2(sim, num, i)
           && !tr_player_solid_tile2(sim, num - 1, i)
           && !tr_player_solid_tile2(sim, num + 1, i))
        i++;
    i++;
    i--;
    push_y_up -= 14;
    *world_y = i * 16;
    (void)push_y_up;
}

static int rect_contains_point(int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                               int32_t px, int32_t py)
{
    /* Microsoft.Xna.Framework.Rectangle.Contains(Point). */
    return px >= rx && py >= ry && px < rx + rw && py < ry + rh;
}

static int would_spot_overlap_sentry(const tr_tick_sim_t *sim, int32_t world_x,
                                     int32_t world_y, int lightning)
{
    int32_t i;
    int32_t n;
    int32_t vx;
    int32_t vy;
    int32_t vx2;
    int32_t vx3;
    const tr_tick_projectile_t *proj;
    int32_t hx;
    int32_t hy;
    int32_t hw;
    int32_t hh;

    /* Player.WouldSpotOverlapWithSentry Player.cs 43346. */
    vx = world_x;
    vy = world_y - 8;
    vx2 = world_x + 16;
    vx3 = world_x - 16;
    n = sim->projectile_count;
    if (n > 1000)
        n = 1000;
    for (i = 0; i < n; i++) {
        proj = &sim->projectiles[i];
        if (!proj->active || !proj->sentry)
            continue;
        hx = tr_f32_to_i32(proj->position.x);
        hy = tr_f32_to_i32(proj->position.y);
        hw = proj->width;
        hh = proj->height;
        if (!lightning && hx > 30) {
            hx += hw / 2;
            hw = 30;
            hx -= hw / 2;
        }
        if (rect_contains_point(hx, hy, hw, hh, vx, vy)
            || rect_contains_point(hx, hy, hw, hh, vx2, vy)
            || rect_contains_point(hx, hy, hw, hh, vx3, vy))
            return 1;
    }
    return 0;
}

static int dirt_rod_target(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;

    /* Player.ItemCheck_IsValidDirtRodTarget Player.cs 43033. */
    if (!sim->ck || !sim->ck->world_owned)
        return 0;
    w = wu_wc(sim);
    if (!wu_in_array(w, x, y) || !wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    if (t == 0 || t == 2 || t == 23 || t == 109 || t == 199 || t == 477)
        return 1;
    return t == 492 ? 1 : 0;
}

static int check_usability_of_projectiles(const tr_tick_sim_t *sim,
                                          const tr_tick_player_t *p, int can_use)
{
    int32_t i;
    int32_t n;

    /* Player.ItemCheck_CheckUsabilityOfProjectiles Player.cs 42892.
     * Projectile.CheckUsability Projectile.cs 37761. */
    n = sim->projectile_count;
    if (n > 1000)
        n = 1000;
    for (i = 0; i < n; i++) {
        if (sim->projectiles[i].active
            && sim->projectiles[i].owner == p->who_am_i
            && sim->projectiles[i].ai_style == 160)
            can_use = 0;
    }
    return can_use;
}

static void vec_rotated_by(float *x, float *y, float radians)
{
    float c;
    float s;
    float nx;
    float ny;

    c = (float)cos((double)radians); /* Utils.RotatedBy: double Math.Cos */
    s = (float)sin((double)radians);
    nx = *x * c - *y * s;
    ny = *x * s + *y * c;
    *x = nx;
    *y = ny;
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int ck_set_rect(tr_ck_value_t *obj, const char *name, int32_t x, int32_t y,
                       int32_t w, int32_t h)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_RECT)
        return -1;
    f->u.rect.x = x;
    f->u.rect.y = y;
    f->u.rect.w = w;
    f->u.rect.h = h;
    return 0;
}

static int ck_set_color(tr_ck_value_t *obj, const char *name, uint8_t r, uint8_t g,
                        uint8_t b, uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_COLOR)
        return -1;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return 0;
}

static tr_ck_value_t *dust_array_item(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || !arr->u.seq.items)
        return NULL;
    if (index < 0 || index >= arr->n)
        return NULL;
    if (arr->u.seq.items[index].kind != TR_CK_KIND_OBJECT)
        return NULL;
    return &arr->u.seq.items[index];
}

static int dust_is_active(tr_ck_value_t *obj)
{
    tr_ck_value_t *f = ck_obj_field(obj, "active");

    return f && f->kind == TR_CK_KIND_BOOL && f->b;
}

static int drink_color(int32_t type, int32_t idx, uint8_t *r, uint8_t *g,
                       uint8_t *b)
{
    /* ItemID.Sets.DrinkParticleColors[type][idx]. */
    const tr_drink_colors_t *e = drink_entry(type);
    if (!e || idx < 0 || idx >= e->n)
        return -1;
    *r = e->rgb[idx][0];
    *g = e->rgb[idx][1];
    *b = e->rgb[idx][2];
    return 0;
}

static int dust_fill_new(tr_tick_sim_t *sim, tr_ck_value_t *dust, int32_t index,
                         float pos_x, float pos_y, int32_t width, int32_t height,
                         int32_t type, float speed_x, float speed_y,
                         int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb,
                         uint8_t ca, float scale)
{
    int32_t num2 = width;
    int32_t num3 = height;
    int32_t num4;
    int32_t fx;
    int32_t fy;
    float vx;
    float vy;
    float sc;

    /* Dust.NewDust Dust.cs 197-234. Type 284 skips the later specials. */
    if (num2 < 5)
        num2 = 5;
    if (num3 < 5)
        num3 = 5;
    ck_set_f32(dust, "fadeIn", 0.0f);
    ck_set_bool(dust, "active", 1);
    ck_set_i32(dust, "type", type);
    ck_set_bool(dust, "noGravity", 0);
    ck_set_color(dust, "color", cr, cg, cb, ca);
    ck_set_i32(dust, "alpha", alpha);
    fx = tr_rng_next_max(&sim->main_rand, num2 - 4, 161u);
    fy = tr_rng_next_max(&sim->main_rand, num3 - 4, 161u);
    ck_set_vec2(dust, "position", pos_x + (float)fx + 4.0f,
                pos_y + (float)fy + 4.0f);
    vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 161u) * 0.1f
        + speed_x;
    vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 161u) * 0.1f
        + speed_y;
    ck_set_vec2(dust, "velocity", vx, vy);
    fy = 10 * tr_rng_next_max(&sim->main_rand, 3, 161u);
    fx = 10 * type;
    num4 = type;
    while (num4 >= 100) {
        num4 -= 100;
        fx -= 1000;
        fy += 30;
    }
    ck_set_rect(dust, "frame", fx, fy, 8, 8);
    ck_set_bool(dust, "noLightEmittence", 0);
    ck_set_f32(dust, "rotation", 0.0f);
    sc = 1.0f
        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 161u) * 0.01f;
    sc *= scale;
    ck_set_f32(dust, "scale", sc);
    ck_set_bool(dust, "noLight", 0);
    ck_set_bool(dust, "firstFrame", 1);
    ck_set_i32(dust, "dustIndex", index);
    /* The tree pool is still the live copy; mirror the filled slot into
     * sim->dust[] for the typed readers and the store write-back. */
    return tr_world_dust_typed_sync_slot(sim, index);
}

static int dust_new_drink(tr_tick_sim_t *sim, float pos_x, float pos_y,
                          int32_t type, float speed_x, float speed_y,
                          int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb,
                          uint8_t ca, float scale, int32_t *out_slot)
{
    int32_t i;
    int32_t maxd;
    tr_ck_value_t *dust;
    int rc;

    /* Dust.NewDust Dust.cs 144-195 then NewDustPerfect 99-105. */
    *out_slot = 6000;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    {
        int32_t num;
        int32_t left;
        int32_t top;
        int32_t right;
        int32_t bottom;
        int32_t vl;
        int32_t vt;
        int32_t vr;
        int32_t vb;

        num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
        left = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
        top = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
        right = left + sim->world.screen_width + num * 2;
        bottom = top + sim->world.screen_height + num * 2;
        vl = tr_f32_to_i32(pos_x);
        vt = tr_f32_to_i32(pos_y);
        vr = vl + 10;
        vb = vt + 10;
        if (vl >= right || vr <= left || vt >= bottom || vb <= top)
            return TR_TICK_OK;
    }
    maxd = sim->world.max_dust_to_draw;
    for (i = 0; i < 6000; i++) {
        dust = dust_array_item(sim, i);
        if (!dust)
            break;
        if (dust_is_active(dust))
            continue;
        if (maxd > 0 && (double)i > (double)maxd * 0.9) {
            if (tr_rng_next_max(&sim->main_rand, 4, 161u) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.8) {
            if (tr_rng_next_max(&sim->main_rand, 3, 161u) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.7) {
            if (tr_rng_next_max(&sim->main_rand, 2, 161u) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.6) {
            if (tr_rng_next_max(&sim->main_rand, 4, 161u) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.5) {
            if (tr_rng_next_max(&sim->main_rand, 5, 161u) == 0)
                return TR_TICK_OK;
        } else {
            sim->world.dust_d_count = 0.0f;
        }
        rc = dust_fill_new(sim, dust, i, pos_x, pos_y, 0, 0, type, speed_x,
                           speed_y, alpha, cr, cg, cb, ca, scale);
        if (rc != TR_TICK_OK)
            return rc;
        *out_slot = i;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int mouth_position(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          float *mx, float *my)
{
    float hitbox;
    float cx;
    float cy;
    float spin_x;
    float spin_y;
    float num;
    float vx;
    float vy;
    float v2x;
    float v2y;
    int32_t num2;
    float dx;
    float dy;

    /* Player.MouthPosition Player.cs 2884. */
    if (p->mount.active && !tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MouthPosition mount type %d Player.cs:2886",
                                (int)p->mount.type);
    if (p->mount.active && p->mount.type == 52) {
        /* DelegateMethods.Mount.WolfMouthPosition DelegateMethods.cs 123. */
        spin_x = (float)(p->direction * 22);
        spin_y = p->grav_dir * -6.0f;
    } else {
        spin_x = (float)(p->direction * 8);
        spin_y = p->grav_dir * -4.0f;
    }
    hitbox = 0.0f;
    if (p->mount.active)
        hitbox = (float)tr_mount_player_offset_hitbox(p);
    else if (p->portable_stool_info.is_in_use)
        hitbox = (float)(p->portable_stool_info.height_boost
                         - p->portable_stool_info.visual_y_offset);
    cx = p->position.x + (float)(p->width / 2);
    cy = p->position.y + 21.0f + hitbox;
    /* RotatedRelativePoint addGfxOffY false. Player.cs 2941. */
    num = p->full_rotation;
    if (p->sleeping.is_sleeping)
        num = 0.0f;
    vx = p->position.x + (float)(p->width / 2);
    vy = p->position.y + (float)p->height + p->gfx_off_y;
    num2 = tr_mount_player_offset(p) / 2 + 4;
    v2x = 0.0f;
    v2y = (float)(-num2);
    {
        float rx = 0.0f;
        float ry = (float)num2;

        vec_rotated_by(&rx, &ry, num);
        v2x += rx;
        v2y += ry;
    }
    dx = cx - vx;
    dy = cy - vy;
    vec_rotated_by(&dx, &dy, num);
    cx = vx + dx + v2x;
    cy = vy + dy + v2y;
    if (p->sleeping.is_sleeping) {
        /* GetSleepingOffsetInfo PlayerSleepingHelper.cs 27-33. */
        cx += p->sleeping.visual_offset_of_bed_base.x * (float)p->direction;
        cy += p->sleeping.visual_offset_of_bed_base.y * p->grav_dir
            + (float)p->sleeping.sleeping_index * p->grav_dir * -4.0f;
    }
    if (p->sitting.is_sitting) {
        /* GetSittingOffsetInfo PlayerSittingHelper.cs 16-28. */
        float seat = -4.0f + (float)(int32_t)p->sitting.offset_for_seat.y;
        cx += (float)(p->sitting.sitting_index * p->direction * 8)
            + p->sitting.offset_for_seat.x * (float)p->direction;
        cy += (float)p->sitting.sitting_index * p->grav_dir * -4.0f
            + p->sitting.offset_for_seat.y * p->grav_dir + seat;
    }
    vec_rotated_by(&spin_x, &spin_y, p->full_rotation);
    *mx = cx + spin_x;
    *my = cy + spin_y;
    return TR_TICK_OK;
}

int tr_npc_any_danger(const tr_tick_sim_t *sim, int ignore_pillars)
{
    /* NPC.AnyDanger(quickBossNPCCheck: false) NPC.cs. */
    int32_t i;

    if (!ignore_pillars && sim->world.npc_moon_lord_countdown > 0)
        return 1;
    if (sim->world.invasion_type > 0)
        return 1;
    if (sim->world.snow_moon || sim->world.pumpkin_moon || sim->world.dd2_event_ongoing)
        return 1;
    for (i = 0; i < 200 && i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];

        if (!n->active || (!n->boss && !tr_npc_sets_danger_that_prevents_other_dangers(n->type)))
            continue;
        if (ignore_pillars
            && (n->type == 422 || n->type == 493 || n->type == 507 || n->type == 517))
            continue;
        return 1;
    }
    return 0;
}

int tr_npc_anyone_near_cultists(const tr_tick_sim_t *sim)
{
    /* NPC.AnyoneNearCultists NPC.cs: Utils.CenteredRectangle(cultist
     * Center, 2500x1500) against a 2500x1500 box on each active player. */
    int32_t i;
    int32_t num = -1;
    int32_t rx, ry;
    const tr_tick_npc_t *c;

    for (i = 0; i < 200 && i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == 437) {
            num = i;
            break;
        }
    }
    if (num < 0)
        return 0;
    c = &sim->npcs[num];
    rx = (int32_t)(c->position.x + (float)(c->width / 2) - 1250.0f);
    ry = (int32_t)(c->position.y + (float)(c->height / 2) - 750.0f);
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        int32_t px, py;

        if (!pl->active)
            continue;
        px = (int32_t)(pl->position.x + (float)(pl->width / 2)) - 1250;
        py = (int32_t)(pl->position.y + (float)(pl->height / 2)) - 750;
        if (rx < px + 2500 && px < rx + 2500 && ry < py + 1500 && py < ry + 1500)
            return 1;
    }
    return 0;
}

int tr_player_item_check_can_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 const tr_tick_item_t *it, int *out)
{
    /* Player.ItemCheck_CheckCanUse Player.cs 42657. Consume + shoot arms. */
    int flag = 1;
    int ammo_ok = 1;
    int rc;
    int32_t shoot;
    int32_t i;
    int32_t n;
    int32_t num2;
    int32_t num3;
    int tool_mode;

    *out = 0;
    if (item_is_air(it))
        return TR_TICK_OK;
    num2 = tr_f32_to_i32((float)sim->world.mouse_x + sim->world.screen_position.x)
        / 16;
    if (p->grav_dir == -1.0f)
        num3 = tr_f32_to_i32(sim->world.screen_position.y
                             + (float)sim->world.screen_height
                             - (float)sim->world.mouse_y) / 16;
    else
        num3 = tr_f32_to_i32((float)sim->world.mouse_y
                             + sim->world.screen_position.y) / 16;
    if (it->type == 3335 && (p->extra_accessory || !expert_mode(sim)))
        flag = 0;
    if (p->pulley && it->fishing_pole > 0)
        return TR_TICK_OK;
    if (p->pulley && tr_item_sets_is_akite(it->type))
        return TR_TICK_OK;
    tool_mode = wires_tool_mode();
    if (it->type == 3611
        && (tool_mode & (1 | 2 | 4 | 8 | 16)) == 0)
        flag = 0;
    if (it->type == 5451 && p->owned_projectile_counts[1020] > 0)
        flag = 0;
    if ((it->type == 3611 || it->type == 3625) && p->wire_operations_cooldown > 0)
        flag = 0;
    if (!check_dd2_crystal_payment(sim, p, it))
        flag = 0;
    if (it->shoot > -1 && tr_proj_sets_is_add2_turret(it->shoot)
        && !p->downed_dd2_event_any_difficulty && !sim->world.dd2_event_ongoing)
        flag = 0;
    if (it->shoot > -1 && tr_proj_sets_is_add2_turret(it->shoot)
        && sim->world.dd2_event_ongoing
        && p->who_am_i == sim->world.my_player) {
        int32_t wx;
        int32_t wy;
        int lightning;

        find_sentry_resting_spot(sim, p, it->shoot, &wx, &wy);
        lightning = (it->shoot == 688 || it->shoot == 689 || it->shoot == 690);
        if (would_spot_overlap_sentry(sim, wx, wy, lightning))
            flag = 0;
    }
    if (it->shoot > -1 && tr_proj_sets_is_add2_turret(it->shoot)
        && p->who_am_i == sim->world.my_player) {
        int32_t wx;
        int32_t wy;
        int32_t tx;
        int32_t ty;

        find_sentry_resting_spot(sim, p, it->shoot, &wx, &wy);
        tx = wx / 16;
        ty = wy / 16;
        ty--;
        if (it->shoot == 688 || it->shoot == 689 || it->shoot == 690) {
            if (collision_solid_tiles(sim, tx, tx, ty - 2, ty))
                flag = 0;
        } else if (wu_solid_tile(sim, tx, ty)) {
            flag = 0;
        }
    }
    if (p->wet && (it->shoot == 85 || it->shoot == 15 || it->shoot == 34))
        flag = 0;
    if (it->make_npc > 0 && !tr_npc_can_release_npcs(sim, p->who_am_i))
        flag = 0;
    if (p->who_am_i == sim->world.my_player && it->type == 603
        && !sim->world.running_collectors_edition)
        flag = 0;
    if (it->type == 1071 || it->type == 1072) {
        /* Player.cs 42722. PaintOrCoating is paint>0 || paintCoating>0. */
        int has_paint = 0;

        for (i = 0; i < 58; i++) {
            if (p->inventory[i].paint != 0
                || p->inventory[i].paint_coating != 0) {
                has_paint = 1;
                break;
            }
        }
        if (!has_paint)
            flag = 0;
    }
    if (p->no_items)
        flag = 0;
    if (it->tile_wand > 0) {
        /* Player.cs 42738. */
        flag = 0;
        for (i = 0; i < 58; i++) {
            if (it->tile_wand == p->inventory[i].type && p->inventory[i].stack > 0) {
                flag = 1;
                break;
            }
        }
    }
    shoot = it->shoot;
    if (shoot == 6 || shoot == 19 || shoot == 33 || shoot == 52
        || shoot == 113 || shoot == 320 || shoot == 333 || shoot == 383
        || shoot == 491 || shoot == 867 || shoot == 902 || shoot == 866) {
        n = sim->projectile_count;
        if (n > 1000)
            n = 1000;
        for (i = 0; i < n; i++) {
            if (sim->projectiles[i].active
                && sim->projectiles[i].owner == sim->world.my_player
                && sim->projectiles[i].type == shoot)
                flag = 0;
        }
    }
    if (shoot == 106) {
        rc = exclusive_proj_out(sim, p, shoot, 6, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (shoot == 272) {
        rc = exclusive_proj_out(sim, p, shoot, 10, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (shoot == 1000) {
        rc = exclusive_proj_out(sim, p, shoot, 3, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (shoot == 13 || shoot == 32 || (shoot >= 230 && shoot <= 235)
        || shoot == 315 || shoot == 331 || shoot == 372) {
        n = sim->projectile_count;
        if (n > 1000)
            n = 1000;
        for (i = 0; i < n; i++) {
            if (sim->projectiles[i].active
                && sim->projectiles[i].owner == sim->world.my_player
                && sim->projectiles[i].type == shoot
                && sim->projectiles[i].ai[0] != 2.0f)
                flag = 0;
        }
    }
    if (shoot == 332) {
        int32_t num8 = 0;

        n = sim->projectile_count;
        if (n > 1000)
            n = 1000;
        for (i = 0; i < n; i++) {
            if (sim->projectiles[i].active
                && sim->projectiles[i].owner == sim->world.my_player
                && sim->projectiles[i].type == shoot
                && sim->projectiles[i].ai[0] != 2.0f)
                num8++;
        }
        if (num8 >= 3)
            flag = 0;
    }
    if (it->potion && p->potion_delay > 0)
        flag = 0;
    if (it->mana > 0 && p->silence)
        flag = 0;
    if (it->mana > 0 && flag) {
        rc = tr_player_item_pay_mana(sim, p, it, flag, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Player.cs 42816-42853. Day blocks Eye/Twins/Destroyer/Skeletron Prime.
     * SummonItemCheck fails when that boss is already alive. */
    if (it->type == 43 && sim->world.day_time && !sim->world.remix_world)
        flag = 0;
    if (it->type == 544 && sim->world.day_time && !sim->world.remix_world)
        flag = 0;
    if (it->type == 556 && sim->world.day_time && !sim->world.remix_world)
        flag = 0;
    if (it->type == 557 && sim->world.day_time && !sim->world.remix_world)
        flag = 0;
    if (it->type == 70 && !zone_bit(p->zone1, 1))
        flag = 0;
    if (it->type == 1133 && !zone_bit(p->zone1, 4))
        flag = 0;
    if (it->type == 5120 && !zone_bit(p->zone1, 5))
        flag = 0;
    if (it->type == 1844 && (sim->world.day_time || sim->world.pumpkin_moon
                             || sim->world.snow_moon
                             || sim->world.dd2_event_ongoing))
        flag = 0;
    if (it->type == 1958 && (sim->world.day_time || sim->world.pumpkin_moon
                             || sim->world.snow_moon
                             || sim->world.dd2_event_ongoing))
        flag = 0;
    if (it->type == 2767 && (!sim->world.day_time || sim->world.eclipse
                             || !sim->world.hard_mode))
        flag = 0;
    if (it->type == 4271 && (sim->world.day_time || sim->world.blood_moon))
        flag = 0;
    /* Player.cs 42849. */
    if (it->type == 3601
        && (!sim->world.npc_downed_golem_boss || !sim->world.hard_mode
            || tr_npc_any_danger(sim, 0) || tr_npc_anyone_near_cultists(sim)))
        flag = 0;
    if (!tr_npc_summon_item_check(sim, it->type))
        flag = 0;
    if (shoot == 17 && flag && p->who_am_i == sim->world.my_player
        && !dirt_rod_target(sim, num2, num3))
        flag = 0;
    if (it->chlorophyte_extractinator_consumable && flag
        && p->who_am_i == sim->world.my_player) {
        const tr_world_t *w;
        uint16_t t;
        int active;

        if (!sim->ck || !sim->ck->world_owned)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "extractinator tile missing Player.cs:42858");
        w = wu_wc(sim);
        active = wu_in_array(w, num2, num3) && wu_active(w, num2, num3);
        t = active ? wu_type(w, num2, num3) : 0;
        if (!active || (t != 642 && t != 219))
            flag = 0;
    }
    if (it->fishing_pole > 0) {
        rc = tr_player_fishing_item_check_bobbers(sim, p, flag, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_item_sets_has_aprojectile_that_has_ausability_check(it->type))
        flag = check_usability_of_projectiles(sim, p, flag);
    if (shoot == 17 && flag && p->who_am_i == sim->world.my_player) {
        /* Player.cs 42870-42884 (npc-combat lane): KillTile(noItem: true);
         * the rod only fires when the tile is gone. */
        if (dirt_rod_target(sim, num2, num3)) {
            const tr_world_t *w;

            rc = tr_tick_kill_tile_noitem(sim, num2, num3);
            if (rc != TR_TICK_OK)
                return rc;
            w = wu_wc(sim);
            if (wu_in_array(w, num2, num3) && wu_active(w, num2, num3))
                flag = 0;
        } else {
            flag = 0;
        }
    }
    rc = tr_player_item_has_ammo(sim, p, it, flag, &ammo_ok);
    if (rc != TR_TICK_OK)
        return rc;
    if (!ammo_ok)
        flag = 0;
    *out = flag;
    return TR_TICK_OK;
}

int tr_player_item_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                    int32_t time_to_add)
{
    /* Player.AddBuff Player.cs 3711. quiet defaults true. Owned by
     * debuffs.c (pet, meleeBuff, LongerExpertDebuff, unknown type). */
    return tr_player_add_buff(sim, p, type, time_to_add, 1);
}

int tr_player_item_apply_potion_delay(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              const tr_tick_item_t *it)
{
    int32_t base_delay;
    int32_t actual;

    /* Player.ApplyPotionDelay Player.cs 42561. TML rewrite. */
    if (it->type == TR_ITEM_STRANGE_BREW) {
        base_delay = tr_rng_next_range(&sim->main_rand, 2400, 4200 + 1, 42591u);
    } else if (it->type == TR_ITEM_RESTORATION) {
        base_delay = p->restoration_delay_time;
    } else if (it->type == TR_ITEM_MUSHROOM) {
        base_delay = p->mushroom_delay_time;
    } else {
        base_delay = p->potion_delay_time;
    }
    /* PotionDelayModifier is schema-skipped (tmodloader_hook). Restored
     * Additive/Multiplicative/Base/Flat are 0, so ApplyTo is 0 and the
     * delay is not applied. Player.cs 42599 / StatModifier.cs 121. */
    actual = (int32_t)(((float)base_delay + 0.0f) * 0.0f * 0.0f + 0.0f);
    if (sim->player_update_full) {
        /* Full Player.Update sets PotionDelayModifier = StatModifier.Default
         * each tick (Player.cs:21271), times 0.75 with pStone. */
        float pm = sim->potion_delay_mult[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)];
        if (pm == 0.0f)
            pm = 1.0f; /* restored: StatModifier.Default */
        actual = (int32_t)(((float)base_delay + 0.0f) * 1.0f * pm + 0.0f);
    }
    if (actual <= 0)
        return TR_TICK_OK;
    p->potion_delay = actual;
    {
        int rc = tr_player_item_add_buff(sim, p, TR_BUFF_POTION_SICKNESS, p->potion_delay);

        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Player.cs 42607-42608. */
    if (it->type == TR_ITEM_MUSHROOM)
        return tr_player_try_to_reset_hunger(sim, p);
    return TR_TICK_OK;
}

static int combat_text_heal(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t w;
    int32_t h;
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    /* CombatText.NewText CombatText.cs 42. netMode 0 so the slot writes
     * run; combatText is schema-skipped (presentation). The two Next
     * draws still happen. */
    if (tr_tick_cosmetic_server(sim))
        return TR_TICK_OK;
    w = p->width;
    h = p->height;
    xmin = -(int32_t)((double)w * 0.5);
    xmax = (int32_t)((double)w * 0.5) + 1;
    ymin = -(int32_t)((double)h * 0.5);
    ymax = (int32_t)((double)h * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
    return TR_TICK_OK;
}

static void set_immune_time_for_all_types(tr_tick_player_t *p, int32_t time)
{
    int32_t i;

    /* Player.SetImmuneTimeForAllTypes Player.cs:31295. */
    p->immune = 1;
    p->immune_time = time;
    for (i = 0; i < TR_PLAYER_HURT_COOLDOWNS; i++)
        p->hurt_cooldowns[i] = time;
}

int tr_player_item_apply_life_and_or_mana(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  const tr_tick_item_t *it)
{
    int32_t num;
    int32_t heal_mana;
    int rc;

    /* Player.ApplyLifeAndOrMana Player.cs 42612. GetHealLife/GetHealMana
     * are item.heal* with empty TML hooks. */
    num = it->heal_life > 0 ? it->heal_life : 0;
    heal_mana = it->heal_mana > 0 ? it->heal_mana : 0;
    if (it->type == TR_ITEM_STRANGE_BREW) {
        int32_t heal_life;
        float num3;
        int32_t num4;

        /* Player.cs:42620. */
        heal_life = it->heal_life;
        num = tr_rng_next_range(&sim->main_rand, heal_life, 120 + 1, 42623u);
        if (sim->world.my_player == p->who_am_i) {
            num3 = (float)tr_rng_next_double(&sim->main_rand, 42625u);
            num4 = 0;
            if (num3 <= 0.1f)
                num4 = 240;
            else if (num3 <= 0.3f)
                num4 = 120;
            else if (num3 <= 0.6f)
                num4 = 60;
            if (num4 > 0)
                set_immune_time_for_all_types(p, num4);
        }
    }
    p->stat_life += num;
    p->stat_mana += heal_mana;
    if (p->stat_life > p->stat_life_max2)
        p->stat_life = p->stat_life_max2;
    if (p->stat_mana > p->stat_mana_max2)
        p->stat_mana = p->stat_mana_max2;
    if (num > 0 && sim->world.my_player == p->who_am_i) {
        rc = combat_text_heal(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (heal_mana > 0) {
        rc = tr_player_item_add_buff(sim, p, TR_BUFF_MANA_SICKNESS, sim->world.player_mana_sick_time);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.my_player == p->who_am_i) {
            rc = combat_text_heal(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_player_item_apply_item_time(tr_tick_item_t *it, tr_tick_player_t *p)
{
    int32_t frames;

    /* Player.ApplyItemTime Player.cs 3082 / SetItemTime 3058. */
    frames = total_use_time(it);
    p->item_time = frames;
    p->item_time_max = frames;
    return TR_TICK_OK;
}

int tr_player_item_emit_drink_particles(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                const tr_tick_item_t *it)
{
    int n;
    float mx = 0.0f;
    float my = 0.0f;
    float px;
    float py;
    float sx;
    float sy;
    float ang;
    float c;
    float s;
    float vx;
    float vy;
    double d0;
    double d1;
    double d2;
    double nscale;
    int32_t color_idx;
    int32_t slot_i;
    uint8_t cr;
    uint8_t cg;
    uint8_t cb;
    uint8_t ca;
    float scale;
    tr_ck_value_t *slot;
    int rc;

    /* ItemCheck_EmitDrinkParticles Player.cs 36413. NextVector2Square /
     * NextFloatDirection / Next / NextFloat always run. NewDust is culled
     * off-camera (Dust.cs 164); NewDustPerfect still writes dust[6000]. */
    if (p->item_animation < 1)
        return TR_TICK_OK;
    n = drink_particle_count(it->type);
    if (n <= 0)
        return TR_TICK_OK;
    rc = mouth_position(sim, p, &mx, &my);
    if (rc != TR_TICK_OK)
        return rc;
    d0 = tr_rng_next_double(&sim->main_rand, 760u);
    d1 = tr_rng_next_double(&sim->main_rand, 760u);
    d2 = tr_rng_next_double(&sim->main_rand, 755u);
    color_idx = tr_rng_next_max(&sim->main_rand, n, 36424u);
    nscale = tr_rng_next_double(&sim->main_rand, 754u);
    px = mx + (float)(8.0 * d0 - 4.0);
    py = my + (float)(8.0 * d1 - 4.0);
    ang = -(float)(3.14159265358979323846 / 5.0)
        * ((float)d2 * 2.0f - 1.0f);
    sx = (float)p->direction * 0.1f;
    sy = (0.0f - p->grav_dir) * 0.1f;
    c = (float)cos((double)ang); /* RotatedBy: double Math.Cos */
    s = (float)sin((double)ang);
    vx = 1.3f * (sx * c - sy * s);
    vy = 1.3f * (sx * s + sy * c);
    scale = 0.8f + 0.2f * (float)nscale;
    if (drink_color(it->type, color_idx, &cr, &cg, &cb) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DrinkParticleColors type %d Player.cs:36418",
                                (int)it->type);
    cr = (uint8_t)((int)((float)cr * 0.7f));
    cg = (uint8_t)((int)((float)cg * 0.7f));
    cb = (uint8_t)((int)((float)cb * 0.7f));
    ca = (uint8_t)((int)(255.0f * 0.7f));
    rc = dust_new_drink(sim, px, py, 284, 0.0f, 0.0f, 0, cr, cg, cb, ca,
                        scale, &slot_i);
    if (rc != TR_TICK_OK)
        return rc;
    slot = dust_array_item(sim, slot_i);
    if (!slot)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[%d] missing Player.cs:36424",
                                (int)slot_i);
    if (dust_set_pos_vel_fade(slot, px, py, vx, vy) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust pos/vel Player.cs:36424");
    return TR_TICK_OK;
}

static int apply_pet_buff_type(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               const tr_tick_item_t *it)
{
    return tr_player_item_add_buff(sim, p, it->buff_type, 3600);
}

int tr_player_item_apply_pet_buffs(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                           const tr_tick_item_t *it)
{
    tr_tick_player_t *mut;
    int32_t num;
    int32_t i;

    /* ItemCheck_ApplyPetBuffs Player.cs 43454-43655. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    mut = (tr_tick_player_t *)p;
    if (it->type == 603 && sim->world.running_collectors_edition)
        return apply_pet_buff_type(sim, mut, it);
    switch (it->type) {
    case 669:
    case 115:
    case 3060:
    case 3628:
    case 3062:
    case 3577:
    case 753:
    case 994:
    case 1169:
    case 1170:
    case 1171:
    case 1172:
    case 1180:
    case 1181:
    case 1182:
    case 1183:
    case 1242:
    case 1157:
    case 1309:
    case 1311:
    case 1837:
    case 1312:
    case 1798:
    case 1799:
    case 1802:
    case 1810:
    case 1927:
    case 1959:
    case 2364:
    case 2365:
    case 3043:
    case 2420:
        return apply_pet_buff_type(sim, mut, it);
    default:
        break;
    }
    if (it->type == 425) {
        num = tr_rng_next_max(&sim->main_rand, 3, 43474u);
        if (num == 0)
            num = 27;
        if (num == 1)
            num = 101;
        if (num == 2)
            num = 102;
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (mut->buff_type[i] == 27 || mut->buff_type[i] == 101
                || mut->buff_type[i] == 102) {
                tr_player_del_buff(mut, i);
                i--;
            }
        }
        return tr_player_item_add_buff(sim, mut, num, 3600);
    }
    if (p->who_am_i == sim->world.my_player) {
        switch (it->type) {
        case 2535:
        case 2551:
        case 2584:
        case 2587:
        case 2621:
        case 2749:
        case 3249:
        case 3474:
        case 3531:
        case 4269:
        case 4273:
        case 4281:
        case 4607:
        case 4758:
        case 5005:
        case 5069:
        case 5114:
            return apply_pet_buff_type(sim, mut, it);
        default:
            break;
        }
    }
    if (p->who_am_i == sim->world.my_player) {
        switch (it->type) {
        case 3855:
        case 3856:
        case 3857:
        case 4365:
        case 4366:
        case 4425:
        case 4550:
        case 4551:
        case 4603:
        case 4604:
        case 4605:
        case 4701:
        case 4735:
        case 4736:
        case 4737:
        case 4777:
        case 4797:
        case 4798:
        case 4799:
        case 4800:
        case 4801:
        case 4802:
        case 4803:
        case 4804:
        case 4805:
        case 4806:
        case 4807:
        case 4808:
        case 4809:
        case 4810:
        case 4811:
        case 4812:
        case 4813:
        case 4814:
        case 4815:
        case 4816:
        case 4817:
        case 4960:
        case 5088:
        case 5089:
        case 5090:
        case 5091:
        case 5098:
        case 5131:
        case 5276:
        case 5297:
        case 5332:
        case 5333:
        case 5400:
            return apply_pet_buff_type(sim, mut, it);
        default:
            break;
        }
    }
    return TR_TICK_OK;
}

int tr_player_item_consume_stack(tr_tick_sim_t *sim, tr_tick_player_t *p,
                         tr_tick_item_t *it)
{
    int flag6;

    /* Player.cs 36142. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    /* tileWand consume lives in item_check.c Player.cs 36127, then this
     * consumable arm. */
    if (!(p->item_time_max != 0 && p->item_time == p->item_time_max
          && it->consumable))
        return TR_TICK_OK;
    flag6 = 1;
    if (tr_item_defaults_damage_class_type_id((uint32_t)it->type) == 4) {
        /* item.ranged CountsAsClass(Ranged). Player.cs 36144. */
        if (p->huntress_ammo_cost90
            && tr_rng_next_max(&sim->main_rand, 10, 36145u) == 0)
            flag6 = 0;
        if (p->chloro_ammo_cost80
            && tr_rng_next_max(&sim->main_rand, 5, 36148u) == 0)
            flag6 = 0;
        if (p->ammo_cost80
            && tr_rng_next_max(&sim->main_rand, 5, 36151u) == 0)
            flag6 = 0;
        if (p->ammo_cost75
            && tr_rng_next_max(&sim->main_rand, 4, 36154u) == 0)
            flag6 = 0;
    }
    if (tr_item_defaults_damage_class_type_id((uint32_t)it->type) == 9) {
        /* ThrownCost50/33 restore false. Player.cs 36159. */
    }
    if (tr_item_sets_common_coin(it->type))
        flag6 = 1;
    if (!tr_item_sets_force_consumption_is_null(it->type))
        flag6 = tr_item_sets_force_consumption(it->type);
    if (!flag6)
        return TR_TICK_OK;
    if (it->stack > 0)
        it->stack--;
    if (it->stack <= 0) {
        p->item_time = p->item_animation;
        sim->world.block_mouse = 1;
    }
    return TR_TICK_OK;
}
