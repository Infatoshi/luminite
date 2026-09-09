/* Exact port of the inline aiStyle 102 body (Sand Elemental).
 * Oracle: NPC.cs 31238-31560. Census ai_styles.json style=102.
 * Type 541 Sand Elemental. Unknown types fail closed.
 * FindFrame: NPC.cs 52988-53012.
 * Attack tick fires SandnadoHostile (projectile 658) at NPC.cs 31335. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

int tr_npc_style102_supported_type(int32_t type)
{
    return type == 541;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float npc_bottom_x(const tr_tick_npc_t *npc)
{
    /* Entity.Bottom.X. Entity.cs 129-131. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_bottom_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)npc->height;
}

static float vec2_length(float x, float y)
{
    /* Vector2.Length. float mul, then Sqrt. */
    return (float)sqrt((double)(x * x + y * y));
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    /* Vector2.Distance. */
    float dx = ax - bx;
    float dy = ay - by;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static float npc_distance(const tr_tick_npc_t *npc, float ox, float oy)
{
    /* Entity.Distance. Entity.cs 179. */
    return vec2_distance(npc_center_x(npc), npc_center_y(npc), ox, oy);
}

static float mathhelper_max(float a, float b)
{
    /* MathHelper.Max. FNA MathHelper.cs 271. */
    return (a > b) ? a : b;
}

static float mathhelper_min(float a, float b)
{
    /* MathHelper.Min. FNA MathHelper.cs 287. */
    return (a < b) ? a : b;
}

static float mathhelper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
}

static float mathhelper_catmullrom(float v1, float v2, float v3, float v4,
                                   float amount)
{
    /* MathHelper.CatmullRom. FNA MathHelper.cs 84-104. */
    double amount_squared = amount * amount;
    double amount_cubed = amount_squared * amount;
    return (float)(0.5 * (2.0 * v2
        + (v3 - v1) * amount
        + (2.0 * v1 - 5.0 * v2 + 4.0 * v3 - v4) * amount_squared
        + (3.0 * v2 - v1 - 3.0 * v3 + v4) * amount_cubed));
}

static int32_t to_tile(float v)
{
    /* Utils.ToTileCoordinates. Utils.cs 1035: (int)x >> 4. */
    return tr_f32_to_i32(v) >> 4;
}

static const tr_tick_player_t *player_at(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim)
        return NULL;
    if (i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return &sim->players[0];
    return &sim->players[i];
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y) || !w->liquid)
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static int tile_blocks_hover(const tr_world_t *w, int32_t x, int32_t y)
{
    /* nactive && tileSolid, or liquid > 0. NPC.cs 31450 / 31463. */
    if (tile_nactive(w, x, y) && tr_tile_sets_main_tile_solid((int32_t)tile_type_at(w, x, y)))
        return 1;
    if (tile_liquid(w, x, y) > 0)
        return 1;
    return 0;
}

static int solid_tile3(const tr_tick_sim_t *sim, const tr_world_t *w,
                       int32_t x, int32_t y)
{
    int32_t type;
    /* WorldGen.SolidTile3. WorldGen.cs 52112-52128. */
    if (!tr_worldgen_in_world(x, y, 1, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return 0;
    if (!tile_nactive(w, x, y))
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    if (!tr_tile_sets_main_tile_solid(type))
        return 0;
    if (tr_tile_sets_main_tile_solid_top(type))
        return 0;
    return 1;
}

static void expand_vertically(const tr_tick_sim_t *sim, const tr_world_t *w,
                              int32_t start_x, int32_t start_y,
                              int32_t max_up, int32_t max_down,
                              int32_t *top_y, int32_t *bottom_y)
{
    int32_t i;
    int32_t top;
    int32_t bot;
    /* Collision.ExpandVertically. Collision.cs 2946-2983. */
    top = start_y;
    bot = start_y;
    *top_y = top;
    *bottom_y = bot;
    if (!tr_worldgen_in_world(start_x, start_y, 10, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return;
    for (i = 0; i < max_up; i++) {
        if (top <= 0)
            break;
        if (top < 10)
            break;
        if (!tile_in(w, start_x, top))
            break;
        if (solid_tile3(sim, w, start_x, top))
            break;
        top--;
    }
    for (i = 0; i < max_down; i++) {
        if (bot >= sim->world.max_tiles_y - 10)
            break;
        if (bot > sim->world.max_tiles_y - 10)
            break;
        if (!tile_in(w, start_x, bot))
            break;
        if (solid_tile3(sim, w, start_x, bot))
            break;
        bot++;
    }
    *top_y = top;
    *bottom_y = bot;
}

static int can_spawn_sandstorm_hostile(const tr_tick_sim_t *sim,
                                       const tr_world_t *w,
                                       float pos_x, float pos_y,
                                       int32_t expand_up, int32_t expand_down)
{
    int32_t i;
    int32_t px;
    int32_t py;
    int32_t top_y;
    int32_t bottom_y;
    /* StrayMethods.CanSpawnSandstormHostile. StrayMethods.cs 40-54. */
    px = to_tile(pos_x);
    py = to_tile(pos_y);
    for (i = -1; i <= 1; i++) {
        expand_vertically(sim, w, px + i, py, expand_up, expand_down,
                          &top_y, &bottom_y);
        top_y++;
        bottom_y--;
        if (bottom_y - top_y < 20)
            return 0;
    }
    return 1;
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

static void dust_set_bool(tr_ck_value_t *slot, const char *name, uint8_t v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v;
}

static void dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void dust_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static int dust_get_vec2(tr_ck_value_t *slot, const char *name,
                         float *x, float *y)
{
    tr_ck_value_t *f;
    *x = 0.0f;
    *y = 0.0f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return 0;
    *x = f->u.vec2.x;
    *y = f->u.vec2.y;
    return 1;
}

static void dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b,
                           uint8_t a)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "color");
    if (f && f->kind == TR_CK_KIND_COLOR) {
        f->u.color.r = r;
        f->u.color.g = g;
        f->u.color.b = b;
        f->u.color.a = a;
    }
}

static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y,
                           int32_t line)
{
    /* Dust.NewDust. Dust.cs 145-165. netMode 2, paused, gen, menu, and the
     * screen rectangle return 6000 with no RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs %d",
                            (int)line);
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner. Item.cs 2542-2543. Type 541 -> 251. */
    if (id == 541)
        return 251;
    return 0;
}

static int fire_sandnado(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         int32_t tile_x, int32_t tile_y)
{
    int32_t slot;
    int32_t banner;
    tr_tick_projectile_t *proj;
    int rc;

    /* Projectile.NewProjectile type 658. NPC.cs 31335.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997. */
    rc = tr_projectile_new(sim, (float)(tile_x * 16), (float)(tile_y * 16),
                           0.0f, 0.0f, 658, 0, 0.0f, sim->world.my_player,
                           0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_102 NewProjectile slot %d NPC.cs 31335",
                                (int)slot);
    proj = &sim->projectiles[slot];
    proj->original_damage = proj->damage;
    banner = npc_to_banner(npc_banner_id(npc));
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

static int style102_foot_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 31272-31292. Next(2) always. Post-NewDust NextFloat and
     * RandomVector2 still run when NewDust returns 6000. */
    float vector301_x;
    float vector301_y;
    float bottom_right_x;
    float bottom_right_y;
    float vector302_x;
    float vector302_y;
    float num1564;
    float bot_x;
    float bot_y;
    uint8_t cr;
    uint8_t cg;
    uint8_t cb;
    uint8_t ca;
    int32_t num1565;
    tr_ck_value_t *slot;
    int rc;

    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;

    /* BottomLeft + (0, -12). Entity.cs 138-141. */
    vector301_x = npc->position.x;
    vector301_y = npc->position.y + (float)npc->height - 12.0f;
    bottom_right_x = npc->position.x + (float)npc->width;
    bottom_right_y = npc->position.y + (float)npc->height;
    vector302_x = (float)(-npc->sprite_direction * 10);
    vector302_y = -4.0f;
    /* Color(222, 108, 48) * 0.7f. XNA Color * float truncates toward 0. */
    cr = (uint8_t)((int)((float)222 * 0.7f));
    cg = (uint8_t)((int)((float)108 * 0.7f));
    cb = (uint8_t)((int)((float)48 * 0.7f));
    ca = (uint8_t)((int)((float)255 * 0.7f));
    num1564 = -0.3f + mathhelper_max(npc->velocity.y * 2.0f, 0.0f);
    bot_x = npc_bottom_x(npc);
    bot_y = npc_bottom_y(npc);

    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }

    for (num1565 = 0; num1565 < 2; num1565++) {
        float t0;
        float t1;
        float px;
        float py;
        float vx;
        float vy;

        if (tr_rng_next_max(&sim->main_rand, 2, 31279u) == 0)
            continue;
        rc = dust_new_culled(sim, bot_x, bot_y, 31280);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        t0 = (float)tr_rng_next_double(&sim->main_rand, 31281u);
        t1 = (float)tr_rng_next_double(&sim->main_rand, 31281u);
        px = mathhelper_lerp(vector301_x, bottom_right_x, t0) + vector302_x;
        py = mathhelper_lerp(vector301_y, bottom_right_y, t1) + vector302_y;
        if (num1565 == 1) {
            /* Utils.RandomVector2. Utils.cs 1422. Two NextDouble. */
            px = bot_x + (6.0f - (-6.0f))
                * (float)tr_rng_next_double(&sim->main_rand, 31283u) + (-6.0f);
            py = bot_y + (6.0f - (-6.0f))
                * (float)tr_rng_next_double(&sim->main_rand, 31283u) + (-6.0f);
        }
        dust_get_vec2(slot, "velocity", &vx, &vy);
        vx += (float)npc->sprite_direction * 0.2f;
        vy += num1564;
        dust_set_vec2(slot, "position", px, py);
        dust_set_color(slot, cr, cg, cb, ca);
        dust_set_f32(slot, "scale", 0.8f);
        dust_set_vec2(slot, "velocity", vx, vy);
    }

    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

static int style102_attack_trail(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 float vector304_x, float vector304_y)
{
    /* NPC.cs 31344-31377. Presentation dust; RandomVector2 still runs. */
    float vector307_x = 0.0f;
    float vector307_y = 1500.0f;
    float num1569;
    int32_t i;
    int32_t n;
    tr_ck_value_t *slot;
    int rc;

    if (!(npc->ai[0] < 114.0f && npc->ai[0] > 0.0f))
        return TR_TICK_OK;

    num1569 = (npc->ai[0] - 54.0f) / 30.0f;
    if (!(num1569 < 0.95f && num1569 >= 0.0f))
        return TR_TICK_OK;

    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;

    n = sim->projectile_count;
    if (n > TR_TICK_CS_MAX_PROJECTILES)
        n = TR_TICK_CS_MAX_PROJECTILES;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *p;
        float item3_x;
        float item3_y;
        float value13_x;
        float value13_y;
        float value14_x;
        float value14_y;
        float num1570;
        float num1571;
        float dist;
        float num1572;

        if (i >= n || !sim->projectiles[i].active || sim->projectiles[i].type != 658)
            continue;
        p = &sim->projectiles[i];
        item3_x = p->position.x + (float)(p->width / 2);
        item3_y = p->position.y + (float)(p->height / 2);
        value13_x = mathhelper_catmullrom(
            vector304_x + vector307_x, vector304_x, item3_x,
            item3_x + vector307_x, num1569);
        value13_y = mathhelper_catmullrom(
            vector304_y + vector307_y, vector304_y, item3_y,
            item3_y + vector307_y, num1569);
        value14_x = mathhelper_catmullrom(
            vector304_x + vector307_x, vector304_x, item3_x,
            item3_x + vector307_x, num1569 + 0.05f);
        value14_y = mathhelper_catmullrom(
            vector304_y + vector307_y, vector304_y, item3_y,
            item3_y + vector307_y, num1569 + 0.05f);
        num1570 = num1569;
        if (num1570 > 0.5f)
            num1570 = 1.0f - num1570;
        (void)num1570;
        num1571 = 2.0f;
        dist = vec2_distance(value13_x, value13_y, value14_x, value14_y);
        if (dist > 5.0f)
            num1571 = 3.0f;
        if (dist > 10.0f)
            num1571 = 4.0f;
        for (num1572 = 0.0f; num1572 < num1571; num1572 += 1.0f) {
            float t;
            float px;
            float py;
            float rx;
            float ry;

            rc = dust_new_culled(sim, vector304_x, vector304_y, 31371);
            if (rc != TR_TICK_OK)
                return rc;
            t = num1572 / num1571;
            px = mathhelper_lerp(value13_x, value14_x, t);
            py = mathhelper_lerp(value13_y, value14_y, t);
            /* Utils.RandomVector2(Main.rand, -2f, 2f). Utils.cs 1422. */
            rx = (2.0f - (-2.0f))
                * (float)tr_rng_next_double(&sim->main_rand, 31372u) + (-2.0f);
            ry = (2.0f - (-2.0f))
                * (float)tr_rng_next_double(&sim->main_rand, 31372u) + (-2.0f);
            dust_set_vec2(slot, "position", px + rx, py + ry);
            dust_set_bool(slot, "noLight", 1u);
            dust_set_f32(slot, "scale", 0.3f + num1569);
        }
    }
    return TR_TICK_OK;
}

static int style102_spawn_sandnados(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_world_t *w;
    const tr_tick_player_t *pl;
    float vector305_x;
    float vector305_y;
    int32_t point16_x;
    int32_t point16_y;
    int32_t list_x[3];
    int32_t list_y[3];
    int32_t list_n;
    int32_t num1566;
    int32_t k;
    int rc;

    w = &sim->ck->world;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_102 target NPC.cs 31310");
    vector305_x = pl->position.x + (float)(pl->width / 2)
        + pl->velocity.x * 30.0f;
    vector305_y = pl->position.y + (float)(pl->height / 2);
    if (!(npc_distance(npc, vector305_x, vector305_y) < 2000.0f)) {
        npc->ai[0] = -200.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    point16_x = to_tile(vector305_x);
    point16_y = to_tile(vector305_y);
    list_n = 0;
    for (num1566 = 0; num1566 < 1000; num1566++) {
        int flag105;
        int32_t num1567;
        int32_t start_y;
        int32_t unused_top;
        int32_t bottom_y;

        if (list_n >= 3)
            break;
        flag105 = 0;
        num1567 = tr_rng_next_range(&sim->main_rand, point16_x - 30,
                                    point16_x + 30 + 1, 31318u);
        for (k = 0; k < list_n; k++) {
            int32_t dx = list_x[k] - num1567;
            if (dx < 0)
                dx = -dx;
            if (dx < 10) {
                flag105 = 1;
                break;
            }
        }
        if (flag105)
            continue;
        start_y = point16_y - 20;
        expand_vertically(sim, w, num1567, start_y, 1, 51,
                          &unused_top, &bottom_y);
        if (can_spawn_sandstorm_hostile(sim, w,
                                        (float)num1567 * 16.0f,
                                        (float)(bottom_y - 15) * 16.0f,
                                        15, 15)) {
            list_x[list_n] = num1567;
            list_y[list_n] = bottom_y - 15;
            list_n++;
        }
    }
    for (k = 0; k < list_n; k++) {
        rc = fire_sandnado(sim, npc, list_x[k], list_y[k]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_102(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag98;
    int flag99;
    int flag100;
    int flag101;
    int32_t num1551;
    int32_t num1553;
    float num1554;
    float num1555;
    float num1556;
    float num1557;
    int flag102;
    float num1558;
    float num1559;
    float num1560;
    float num1561;
    int flag103;
    float num1562;
    int flag104;
    int rc;
    const tr_world_t *w;
    int32_t num1574;
    int32_t num1575;
    int32_t num1576;
    int32_t num1577;
    int32_t num1578;
    int32_t num1579;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_102 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_102 has no checkpoint");
    if (!tr_npc_style102_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=102 NPC.cs 31238",
                                (int)npc->type);

    /* NPC.cs 31240-31258. */
    flag98 = 0;
    flag99 = 0;
    flag100 = 1;
    flag101 = 0;
    num1551 = 4;
    num1553 = 0;
    num1554 = 0.2f;
    num1555 = 2.0f;
    num1556 = -0.2f;
    num1557 = -4.0f;
    flag102 = 1;
    num1558 = 2.0f;
    num1559 = 0.1f;
    num1560 = 1.0f;
    num1561 = 0.04f;
    flag103 = 0;
    num1562 = 0.96f;
    flag104 = 1;

    /* NPC.cs 31259-31388. type 541 only. */
    flag102 = 0;
    npc->rotation = npc->velocity.x * 0.04f;
    npc->sprite_direction = (npc->direction > 0) ? 1 : -1;
    num1553 = 3;
    num1556 = -0.1f;
    num1554 = 0.1f;
    {
        float num1563 = (float)npc->life / (float)npc->life_max;
        num1558 += (1.0f - num1563) * 2.0f;
        num1559 += (1.0f - num1563) * 0.02f;
        if (num1563 < 0.5f)
            npc->knock_back_resist = 0.0f;
    }

    rc = style102_foot_dust(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    npc->local_ai[2] = 0.0f;
    if (npc->ai[0] < 0.0f)
        npc->ai[0] = mathhelper_min(npc->ai[0] + 1.0f, 0.0f);

    if (npc->ai[0] > 0.0f) {
        float vector304_x;
        float vector304_y;

        flag104 = 0;
        flag103 = 1;
        npc->ai[0] += 1.0f;
        if (npc->ai[0] >= 135.0f) {
            npc->ai[0] = -300.0f;
            npc->net_update = 1;
        }
        vector304_x = npc_center_x(npc) + 1.0f * (float)npc->direction * 50.0f;
        vector304_y = npc_center_y(npc) - 6.0f;
        if (npc->ai[0] == 54.0f && sim->world.net_mode != 1) {
            rc = style102_spawn_sandnados(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = style102_attack_trail(sim, npc, vector304_x, vector304_y);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->ai[0] == 0.0f) {
        npc->ai[0] = 1.0f;
        npc->net_update = 1;
        flag103 = 1;
    }

    if (npc->just_hit)
        npc->local_ai[2] = 0.0f;

    if (!flag99) {
        if (npc->local_ai[2] >= 0.0f) {
            float num1573 = 16.0f;
            int flag106 = 0;
            int flag107 = 0;
            if (npc->position.x > npc->local_ai[0] - num1573
                && npc->position.x < npc->local_ai[0] + num1573) {
                flag106 = 1;
            } else if ((npc->velocity.x < 0.0f && npc->direction > 0)
                       || (npc->velocity.x > 0.0f && npc->direction < 0)) {
                flag106 = 1;
                num1573 += 24.0f;
            }
            if (npc->position.y > npc->local_ai[1] - num1573
                && npc->position.y < npc->local_ai[1] + num1573)
                flag107 = 1;
            if (flag106 && flag107) {
                npc->local_ai[2] += 1.0f;
                if (npc->local_ai[2] >= 30.0f && num1573 == 16.0f)
                    flag98 = 1;
                if (npc->local_ai[2] >= 60.0f) {
                    npc->local_ai[2] = -180.0f;
                    npc->direction *= -1;
                    npc->velocity.x *= -1.0f;
                    npc->collide_x = 0;
                }
            } else {
                npc->local_ai[0] = npc->position.x;
                npc->local_ai[1] = npc->position.y;
                npc->local_ai[2] = 0.0f;
            }
            if (flag104) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            const tr_tick_player_t *pl;
            npc->local_ai[2] += 1.0f;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_102 localAI[2]<0 target NPC.cs 31433");
            npc->direction = ((pl->position.x + (float)(pl->width / 2)
                               > npc_center_x(npc)) ? 1 : -1);
        }
    }

    num1574 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f)
        + npc->direction * 2;
    num1575 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    num1576 = tr_f32_to_i32(npc_bottom_y(npc)) / 16;
    num1577 = tr_f32_to_i32(npc_bottom_x(npc)) / 16;

    if (flag103) {
        npc->velocity.x *= num1562;
        npc->velocity.y *= num1562;
        return TR_TICK_OK;
    }

    w = &sim->ck->world;
    for (num1578 = num1575; num1578 < num1575 + num1551; num1578++) {
        if (tile_blocks_hover(w, num1574, num1578)) {
            if (num1578 <= num1575 + 1)
                flag101 = 1;
            flag100 = 0;
            break;
        }
    }
    for (num1579 = num1576; num1579 < num1576 + num1553; num1579++) {
        if (tile_blocks_hover(w, num1577, num1579)) {
            flag101 = 1;
            flag100 = 0;
            break;
        }
    }
    if (flag102) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_102 flag102 tile scan NPC.cs 31470");
    }

    if (flag98) {
        flag101 = 0;
        flag100 = 1;
    }

    if (flag100) {
        npc->velocity.y += num1554;
        if (npc->velocity.y > num1555)
            npc->velocity.y = num1555;
    } else {
        if ((npc->direction_y < 0 && npc->velocity.y > 0.0f) || flag101)
            npc->velocity.y += num1556;
        if (npc->velocity.y < num1557)
            npc->velocity.y = num1557;
    }

    if (npc->collide_x) {
        npc->velocity.x = npc->old_velocity.x * -0.4f;
        if (npc->direction == -1 && npc->velocity.x > 0.0f && npc->velocity.x < 1.0f)
            npc->velocity.x = 1.0f;
        if (npc->direction == 1 && npc->velocity.x < 0.0f && npc->velocity.x > -1.0f)
            npc->velocity.x = -1.0f;
    }
    if (npc->collide_y) {
        npc->velocity.y = npc->old_velocity.y * -0.25f;
        if (npc->velocity.y > 0.0f && npc->velocity.y < 1.0f)
            npc->velocity.y = 1.0f;
        if (npc->velocity.y < 0.0f && npc->velocity.y > -1.0f)
            npc->velocity.y = -1.0f;
    }

    if (npc->direction == -1 && npc->velocity.x > 0.0f - num1558) {
        npc->velocity.x -= num1559;
        if (npc->velocity.x > num1558)
            npc->velocity.x -= num1559;
        else if (npc->velocity.x > 0.0f)
            npc->velocity.x += num1559 / 2.0f;
        if (npc->velocity.x < 0.0f - num1558)
            npc->velocity.x = 0.0f - num1558;
    } else if (npc->direction == 1 && npc->velocity.x < num1558) {
        npc->velocity.x += num1559;
        if (npc->velocity.x < 0.0f - num1558)
            npc->velocity.x += num1559;
        else if (npc->velocity.x < 0.0f)
            npc->velocity.x -= num1559 / 2.0f;
        if (npc->velocity.x > num1558)
            npc->velocity.x = num1558;
    }

    if (npc->direction_y == -1 && npc->velocity.y > 0.0f - num1560) {
        npc->velocity.y -= num1561;
        if (npc->velocity.y > num1560)
            npc->velocity.y -= num1561 * 1.25f;
        else if (npc->velocity.y > 0.0f)
            npc->velocity.y += num1561 * 0.75f;
        /* Oracle writes 0f - num1558, not num1560. NPC.cs 31548. */
        if (npc->velocity.y < 0.0f - num1560)
            npc->velocity.y = 0.0f - num1558;
    } else if (npc->direction_y == 1 && npc->velocity.y < num1560) {
        npc->velocity.y += num1561;
        if (npc->velocity.y < 0.0f - num1560)
            npc->velocity.y += num1561 * 1.25f;
        else if (npc->velocity.y < 0.0f)
            npc->velocity.y -= num1561 * 0.75f;
        if (npc->velocity.y > num1560)
            npc->velocity.y = num1560;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style102(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 541. NPC.cs 52988-53012. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style102_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-102 type NPC.cs 52988");
    }
    if (npc->ai[0] > 0.0f) {
        float num220 = npc->ai[0];
        if (num220 < 6.0f)
            npc->frame.y = num * 4;
        else if (num220 < 105.0f)
            npc->frame.y = num * tr_f32_to_i32(fmodf(num220 / 8.0f, 4.0f) + 5.0f);
        else if (num220 < 114.0f)
            npc->frame.y = num * 9;
        else if (num220 < 135.0f)
            npc->frame.y = num * tr_f32_to_i32((num220 - 99.0f - 15.0f) / 7.0f + 10.0f);
        else
            npc->frame.y = num;
    } else {
        npc->frame_counter += (double)(vec2_length(npc->velocity.x, npc->velocity.y)
                                       * 0.1f) + 1.0;
        if (npc->frame_counter >= 8.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * 4)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
