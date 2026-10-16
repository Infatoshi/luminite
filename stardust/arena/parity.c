/* parity: step the real CPU tick (tick_env's RL tick) and the slim arena
 * tick side by side from the same state and compare every slim field
 * after every tick.
 *
 *   parity [--episodes N] [--steps S] [--seed0 K] [--policy random|hunt|mix]
 *          [--input CHECKPOINT] [--verbose 1] [--fence N] [--battle 0|1]
 *          [--player-full 0|1] [--client 0|1] [--phases 1] [--slim 0] [--weights CKPT]
 *          [--jobs J]
 *   parity --export PATH     write the arena init blob for the GPU env
 *
 * Each episode forks from the loaded state, seeds main_rand like tick_env
 * (seed = seed0 + episode), imports the real sim into the slim one, then
 * runs S steps of frame_skip 4. The first differing field ends the episode
 * and is reported with its tick; a slim unported site ends it too, and so
 * does the player's death (a clean episode, counted as died).
 * Output ends with one summary line: clean episodes, ticks compared,
 * divergences by field, unported sites. --jobs J runs J episodes at once
 * (default 1); the report is sorted by episode, so it does not depend on J.
 */
#define main te_main
#include "../../hellstone/tests/tick_env.c"
#undef main

#include <time.h>

#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/world/pressure_plate.h"

#include "arena_state.h"
#include "arena_import.inc"
#include "eval_net.h"

/* --weights: a PufferLib checkpoint picks the actions on the real side
 * (sampled, bf16 forward as in real_eval), so parity also covers the
 * states a trained policy visits. */
static const int k_pa_sizes[4] = {3, 2, 2, 9};
static en_net g_net;
static int g_use_net;
/* --slim 0: run the real tick alone (no slim tick, no compare), to list
 * the real tick's own unported stops and deaths for a policy. */
static int g_slim = 1;
/* --rngtrace 1: on a main_rand divergence, print both sides' draw sites
 * for that tick (real: rng_stream call log; slim: tg_host_trace). */
static int g_rngtrace = 0;
/* --dust-stats 1: per episode, print (stderr) the most real Main.dust and
 * Main.gore objects active at once and the dust and gore types seen. */
static int g_dust_stats = 0;
static int g_ds_max[2];
static int g_ds_seen[2][1400];

static void dust_stats_tick(const tr_tick_sim_t *sim)
{
    static const char *names[2] = {"Main.dust", "Main.gore"};
    int which;
    for (which = 0; which < 2; which++) {
        const tr_ck_section_t *sec = &sim->ck->bin_section[3];
        int32_t f;
        for (f = 0; f < sec->field_count; f++) {
            const tr_ck_value_t *arr = &sec->fields[f].value;
            int32_t k, n = 0;
            if (!sec->fields[f].name || strcmp(sec->fields[f].name, names[which]) != 0
                || arr->kind != TR_CK_KIND_ARRAY)
                continue;
            for (k = 0; k < arr->n; k++) {
                const tr_ck_value_t *o = &arr->u.seq.items[k];
                int32_t q, act = 0, type = -1;
                if (o->kind != TR_CK_KIND_OBJECT)
                    continue;
                for (q = 0; q < o->n; q++) {
                    if (!o->u.object.names[q])
                        continue;
                    if (!strcmp(o->u.object.names[q], "active"))
                        act = o->u.object.fields[q].b;
                    else if (!strcmp(o->u.object.names[q], "type"))
                        type = o->u.object.fields[q].u.i32;
                }
                if (!act)
                    continue;
                n++;
                if (type >= 0 && type < 1400)
                    g_ds_seen[which][type]++;
            }
            if (n > g_ds_max[which])
                g_ds_max[which] = n;
        }
    }
}

#ifdef TG_LIGHT_OBS
static void real_obs_px(const tr_tick_sim_t *sim, float *out);
#endif

static void dust_stats_print(int ep, const tr_tick_sim_t *sim)
{
    int which, t;
#ifdef TG_LIGHT_OBS
    {
        /* Mean of each pixel-observation channel at the episode's end. */
        static float px[64 * 36 * 7];
        double m[7] = {0, 0, 0, 0, 0, 0, 0};
        int k;
        real_obs_px(sim, px);
        for (k = 0; k < 64 * 36 * 7; k++)
            m[k % 7] += px[k];
        fprintf(stderr, "obs_px means %.4f %.1f %.1f %.4f %.4f %.4f %.4f time %.0f day %d\n", m[0] / 2304,
                m[1] / 2304, m[2] / 2304, m[3] / 2304, m[4] / 2304, m[5] / 2304, m[6] / 2304,
                sim->world.time, sim->world.day_time);
    }
#endif
    fprintf(stderr, "dust-stats ep %d maxdust %d maxgore %d buffs", ep, g_ds_max[0], g_ds_max[1]);
    for (t = 0; t < (int)(sizeof(sim->players[0].buff_type) / sizeof(sim->players[0].buff_type[0])); t++)
        if (sim->players[0].buff_type[t] > 0 && sim->players[0].buff_time[t] > 0)
            fprintf(stderr, " %d/%d", sim->players[0].buff_type[t], sim->players[0].buff_time[t]);
    for (which = 0; which < 2; which++) {
        fprintf(stderr, which ? " | gore" : " | dust");
        for (t = 0; t < 1400; t++)
            if (g_ds_seen[which][t])
                fprintf(stderr, " %d:%d", t, g_ds_seen[which][t]);
    }
    fprintf(stderr, "\n");
}
static tr_rng_call_t g_rt_calls[4096];
void tg_host_trace(int on);
int tg_host_trace_get(uint32_t *buf, int cap);

static void rt_begin(tr_tick_sim_t *sim)
{
    if (!g_rngtrace)
        return;
    tr_rng_stream_set_verify(&sim->main_rand, g_rt_calls, 4096);
    tg_host_trace(1);
}

static int rt_dump(const tr_tick_sim_t *sim, char *out, int len)
{
    uint32_t ss[4096];
    int n = tg_host_trace_get(ss, 4096);
    int o = 0;
    int k;
    int m = (int)sim->main_rand.call_count;
    if (m > 4096)
        m = 4096;
    {
        /* The first index where the two site lists differ, and a window
         * of both lists from a few draws before it. */
        int d = 0, lo;
        while (d < m && d < n && g_rt_calls[d].site == ss[d])
            d++;
        lo = d > 8 ? d - 8 : 0;
        o += snprintf(out + o, (size_t)(len - o), " | %d real, %d slim; first difference at draw %d | real", m, n, d);
        for (k = lo; k < m && k < lo + 40 && o < len - 16; k++)
            o += snprintf(out + o, (size_t)(len - o), " %u", g_rt_calls[k].site);
        o += snprintf(out + o, (size_t)(len - o), " | slim");
        for (k = lo; k < n && k < lo + 40 && o < len - 16; k++)
            o += snprintf(out + o, (size_t)(len - o), " %u", ss[k]);
    }
    return o;
}

int tg_host_tick(tg_sim_t *sim, const int32_t *act);
void tg_host_bind_tiles(tg_sim_t *sim);
void tg_host_observe(const tg_sim_t *sim, float *obs, float *info);
void tg_host_seed(tg_sim_t *sim, int32_t seed);
int tg_host_obs_dim(void);
void tg_host_trace(int on);
int tg_host_trace_get(uint32_t *buf, int cap);
int tg_host_phase(tg_sim_t *sim, int phase, int32_t slot, const int32_t *a);

static const char *k_phase_names[14] = {
    "apply", "player", "after_player", "spawn", "before_npcs", "npc", "projectile",
    "before_items", "item", "time", "world", "invasion", "item_check_grab", "locomotion"
};

/* The real tick split at the same phase boundaries as tg_run_in_world.
 * Between-phase blocks are copied from src/tick/tick_in_world.c (static
 * there). Returns the real rc. */
static int real_phase(tr_tick_sim_t *sim, int phase, int32_t slot, const int32_t *a)
{
    int32_t i;
    switch (phase) {
    case 0: {
        tr_tick_action_t act;
        int rc;
        make_action(sim, a, &act);
        rc = tr_client_frame_before_tick(sim, 0);
        if (rc == TR_TICK_OK)
            rc = tr_tick_apply_action(sim, &act);
        if (rc == TR_TICK_OK)
            tr_client_frame_after_action(sim, act.mouse_left || act.use,
                                         act.mouse_right || act.interact);
        return rc;
    }
    case 1:
        sim->in_world_tick = 1;
        return tr_tick_phase_run(sim, "player", TR_TICK_SLOT_NONE);
    case 2: {
        int32_t s = sim->world.my_player;
        tr_tick_player_t *p = &sim->players[s];
        if (sim->player_update_full) {
            /* tick_in_world.c full arm: shader obstruction (presentation,
             * not kept), the composed tail, then gameUpdateCount++. */
            if (p->active) {
                int rc = tr_player_update_full_tail(sim, s);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            sim->world.game_update_count++;
            return TR_TICK_OK;
        }
        int32_t tx = tr_f32_to_i32(((float)sim->world.mouse_x + sim->world.screen_position.x) / 16.0f);
        int32_t ty = tr_f32_to_i32(((float)sim->world.mouse_y + sim->world.screen_position.y) / 16.0f);
        if (p->grav_dir == -1.0f)
            ty = tr_f32_to_i32((sim->world.screen_position.y + (float)sim->world.screen_height
                                - (float)sim->world.mouse_y) / 16.0f);
        if (tx >= sim->world.max_tiles_x - 5) tx = sim->world.max_tiles_x - 5;
        if (ty >= sim->world.max_tiles_y - 5) ty = sim->world.max_tiles_y - 5;
        if (tx < 5) tx = 5;
        if (ty < 5) ty = 5;
        sim->world.player_tile_target_x = tx;
        sim->world.player_tile_target_y = ty;
        {
            float v = p->shader_obstruction_internal_value;
            float dir = p->behind_back_wall ? 1.0f : -1.0f;
            v += dir * -0.005f;
            if (v < -0.1f) v = -0.1f;
            if (v > 1.1f) v = 1.1f;
            p->shader_obstruction_internal_value = v;
            if (v < 0.0f) v = 0.0f;
            if (v > 1.0f) v = 1.0f;
            p->storm_shader_obstruction = v;
        }
        p->last_chest = p->chest;
        if (!sim->player_update_abort) {
            p->extra_accessory_slots = 0;
            if (p->immune) {
                p->immune_time--;
                if (p->immune_time <= 0) {
                    p->immune = 0;
                    p->immune_no_blink = 0;
                }
                if (p->immune_no_blink)
                    p->immune_alpha = 0;
                else {
                    p->immune_alpha += p->immune_alpha_direction * 50;
                    if (p->immune_alpha <= 50) p->immune_alpha_direction = 1;
                    else if (p->immune_alpha >= 205) p->immune_alpha_direction = -1;
                }
            } else {
                p->immune_alpha = 0;
            }
            for (i = 0; i < 5; i++)
                if (p->hurt_cooldowns[i] > 0)
                    p->hurt_cooldowns[i]--;
            if (p->petal_timer > 0) p->petal_timer--;
            if (p->shadow_dodge_timer > 0) p->shadow_dodge_timer--;
            if (p->bone_glove_timer > 0) p->bone_glove_timer--;
            if (p->crystal_leaf_cooldown > 0) p->crystal_leaf_cooldown--;
            p->potion_delay_time = sim->world.item_potion_delay;
            p->restoration_delay_time = sim->world.item_restoration_delay;
            p->mushroom_delay_time = sim->world.item_mushroom_delay;
        }
        sim->world.game_update_count++;
        return TR_TICK_OK; /* RevengeManager _gameTime lives in the ck tree only */
    }
    case 3: {
        int rc = tr_tick_phase_run(sim, "spawn_npc", TR_TICK_SLOT_NONE);
        if (rc == TR_TICK_OK && sim->arena_despawn_critters)
            for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++)
                if (sim->npcs[i].active && sim->npcs[i].catch_item > 0)
                    sim->npcs[i].active = 0;
        return rc;
    }
    case 4:
        sim->players[0].nearby_active_npcs = 0.0f;
        sim->players[0].town_npcs = 0.0f;
        /* check_boss_indexes: boss indexes stay -1 in the arena. */
        sim->world.npc_tax_collector = 0;
        memset(sim->world.npc_npcs_found_for_check_active, 0,
               sizeof(sim->world.npc_npcs_found_for_check_active));
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            if (n->active && n->type >= 0 && n->type < 688)
                sim->world.npc_npcs_found_for_check_active[n->type] = 1;
        }
        if (sim->world.npc_off_set_delay_time > 0)
            sim->world.npc_off_set_delay_time--;
        return TR_TICK_OK;
    case 5:
        return tr_tick_phase_run(sim, "npc", slot);
    case 6:
        return tr_tick_phase_run(sim, "projectile", slot);
    case 7:
        sim->world.item_number_of_new_items = 0;
        return TR_TICK_OK;
    case 8:
        return tr_tick_phase_run(sim, "item", slot);
    case 9: {
        /* tick_in_world.c: dust, popup text, then time. */
        int rc = tr_tick_phase_run(sim, "dust", TR_TICK_SLOT_NONE);
        if (rc == TR_TICK_OK)
            rc = tr_tick_phase_run(sim, "popup", TR_TICK_SLOT_NONE);
        if (rc == TR_TICK_OK)
            rc = tr_tick_phase_run(sim, "time", TR_TICK_SLOT_NONE);
        return rc;
    }
    case 10:
        return tr_tick_phase_run(sim, "world", TR_TICK_SLOT_NONE);
    case 11:
        return tr_tick_phase_run(sim, "invasion", TR_TICK_SLOT_NONE);
    case 12: {
        tr_tick_player_t *p = &sim->players[0];
        int rc;
        if (!p->active || sim->player_update_full)
            return TR_TICK_OK;
        if (p->control_use_item || p->item_animation > 0 || sim->world.mouse_x != 0
            || sim->world.mouse_y != 0) {
            rc = tr_tick_player_item_check(sim, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return tr_tick_player_grab_items(sim, 0);
    }
    case 13:
        if (g_player_full)
            te_fence(sim);
        else
            rl_locomotion(sim);
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++)
            if (sim->npcs[i].active && sim->npcs[i].catch_item > 0)
                sim->npcs[i].active = 0;
        sim->players[0].is_controlled_by_film = 0;
        sim->world.ded_serv = sim->client.on ? 0 : 1;
        sim->world.net_mode = 0;
        sim->world.game_menu = 0;
        sim->world.my_player = 0;
        sim->in_world_tick = 0;
        return TR_TICK_OK;
    }
    return TR_TICK_ERR_ARG;
}

/* hdr[5] = PB_OPTS: the slim's fence_tiles, fence_x and god were set from
 * this export's options (terraria.cu and gpu_parity refuse a blob without
 * it, so an old blob cannot run unfenced by default). */
enum { PB_MAGIC = 0x41524e41 /* ARNA */, PB_VERSION = 3, PB_OPTS = 0x5354504f /* OPTS */ };
/* Main.player[255] as a slim record (tg_ck_t player_ext, blob v3). */
static tg_player_t g_player_ext;

#include "terraria/item/item.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/npc/npc.h"
#include "terraria/tile_query.h"
#include "terraria/world/game_mode.h"

/* The item types the arena can put in the world: Gel, the slime banners,
 * coins, heart and star pickups, and what a slime can carry
 * (AI_001_Slimes_GenerateItemInsideBody, NPC.cs 46435). */
static const int32_t k_item_def_types[] = {
    23, 1683, 2908, 2976, 2928, 2960, 2955, 2899, 2964, 2968, 2992, 2940,
    71, 72, 73, 74, 58, 184,
    290, 292, 296, 2322, 2350, 8, 166, 965,
    11, 12, 13, 14, 699, 700, 701, 702,
    4343, 4344, 4367, 4368, 4369, 4370, 4371, 4612, 4674,
    /* vulture and umbrella slime banners, umbrella hat */
    1693, 1690, 1243,
    /* flying fish: banner, drops (rules 5586-5588) */
    1646, 4021, 4057, 282,
    /* antlion: banner, drops (rules 1731-1732) */
    1618, 4012, 323,
    /* King Slime (arena-ks): trophy, saddle, mask, ninja armor, hook, slime
     * gun, solidifier, Lesser Healing Potion */
    2489, 2430, 2493, 256, 257, 258, 2585, 2610, 998, 28,
    /* Slime Staff (rule 43, 1/10000; common with King Slime's minions) */
    1309,
    /* Eye of Cthulhu (arena-eoc): trophy, 2112, 1299, crimson 880 / 2171,
     * corruption 47 / 56 / 59 */
    1360, 2112, 1299, 880, 2171, 47, 56, 59,
    /* night spawns: Demon Eye and Zombie banners; Black Lens, Lens; Shackle,
     * Zombie Arm, 5332, Wooden Arrow (Torch 8 and Gel above) */
    1639, 1701, 236, 38, 216, 1304, 5332, 40,
    /* The Groom and The Bride: banners, Top Hat, 4271, Wedding Veil, Wedding Dress */
    2985, 4541, 239, 4271, 3478, 3479,
    /* Raincoat Zombie: banner, Rain Coat / Rain Hat (1135, 1136) */
    1678, 1135, 1136,
    /* Eater of Worlds: Shadow Scale, trophy, Eater's Bone, mask (Demonite Ore
     * 56 above) */
    86, 1361, 994, 2111
};
enum { TG_N_ITEM_DEFS = (int)(sizeof(k_item_def_types) / sizeof(k_item_def_types[0])) };

/* The slim def rows from the verified Item.SetDefaults dump and item sets.
 * prefix_draws: Item.Prefix(-1) on the fresh item draws (CanHavePrefixes
 * and maxStack 1), measured on a scratch copy of main_rand. */
static int tg_build_item_defs(tr_tick_sim_t *sim, tg_item_def_t *defs, int16_t *index)
{
    int k;
    for (k = 0; k < TG_ITEM_TYPES; k++)
        index[k] = -1;
    for (k = 0; k < TG_N_ITEM_DEFS; k++) {
        int32_t type = k_item_def_types[k];
        tr_tick_item_t tmp;
        tr_rng_stream_t saved = sim->main_rand;
        uint64_t before;
        memset(&defs[k], 0, sizeof(defs[k]));
        if (tr_item_apply_defaults(&tmp, (uint32_t)type) != TR_TICK_OK)
            return 1;
        tg_import_item(&defs[k].it, &tmp);
        defs[k].decay = tr_item_sets_item_spawn_decay_speed(type);
        defs[k].spawn_offset = tr_item_sets_overflow_protection_time_offset(type);
        defs[k].new_and_shiny = tr_item_sets_never_appears_as_new_in_inventory(type) ? 0 : 1;
        defs[k].is_pickup = tr_item_sets_is_apickup(type) ? 1 : 0;
        defs[k].nebula = tr_item_sets_nebula_pickup(type) ? 1 : 0;
        before = sim->main_rand.draw_count;
        sim->main_rand.verify = 0;
        sim->main_rand.calls = NULL;
        if (tr_item_prefix(sim, &tmp, -1) != TR_TICK_OK)
            defs[k].prefix_draws = 1;
        if (sim->main_rand.draw_count != before)
            defs[k].prefix_draws = 1;
        sim->main_rand = saved;
        index[type] = (int16_t)k;
    }
    return 0;
}

static tg_item_def_t g_item_defs[TG_N_ITEM_DEFS];
static int16_t g_item_def_index[TG_ITEM_TYPES];

/* Slim view of the real world: same tile arrays, no scene tables (the slim
 * biome scan then reads tiles, the path the GPU tables are checked against). */
static tg_ck_t g_host_ck;

/* Main.dust in the real checkpoint tree (bin section 3), read the way
 * src/tick/dust_update.c reads it. */
typedef struct {
    int active, no_gravity, type, alpha;
    float px, py, vx, vy, scale, fade_in;
} real_dust_t;

static const tr_ck_value_t *real_pool(const tr_tick_sim_t *sim, const char *name)
{
    const tr_ck_section_t *sec = &sim->ck->bin_section[3];
    int32_t f;
    for (f = 0; f < sec->field_count; f++)
        if (sec->fields[f].name && !strcmp(sec->fields[f].name, name)
            && sec->fields[f].value.kind == TR_CK_KIND_ARRAY)
            return &sec->fields[f].value;
    return NULL;
}

static const tr_ck_value_t *real_dust_pool(const tr_tick_sim_t *sim)
{
    return real_pool(sim, "Main.dust");
}

static void real_dust_get(const tr_ck_value_t *o, real_dust_t *d);

/* Live Main.gore slots (arena_combat.h tg_gore_new keeps the count). */
static int32_t real_gore_count(const tr_tick_sim_t *sim)
{
    const tr_ck_value_t *pool = real_pool(sim, "Main.gore");
    int32_t i;
    int32_t n = 0;
    if (!pool)
        return 0;
    for (i = 0; i < pool->n && i < 600; i++) {
        real_dust_t r;
        real_dust_get(&pool->u.seq.items[i], &r);
        n += r.active != 0;
    }
    return n;
}

static void real_dust_get(const tr_ck_value_t *o, real_dust_t *d)
{
    int32_t q;
    memset(d, 0, sizeof(*d));
    d->type = -1;
    if (o->kind != TR_CK_KIND_OBJECT)
        return;
    for (q = 0; q < o->n; q++) {
        const char *n = o->u.object.names[q];
        const tr_ck_value_t *v = &o->u.object.fields[q];
        if (!n)
            continue;
        if (!strcmp(n, "active")) d->active = v->b;
        else if (!strcmp(n, "noGravity")) d->no_gravity = v->b;
        else if (!strcmp(n, "type")) d->type = v->u.i32;
        else if (!strcmp(n, "position")) { d->px = v->u.vec2.x; d->py = v->u.vec2.y; }
        else if (!strcmp(n, "velocity")) { d->vx = v->u.vec2.x; d->vy = v->u.vec2.y; }
        else if (!strcmp(n, "scale")) d->scale = v->u.f32;
        else if (!strcmp(n, "fadeIn")) d->fade_in = v->u.f32;
        else if (!strcmp(n, "alpha")) d->alpha = v->u.i32;
    }
}

/* The real live dust into the slim pool and the live gore count
 * (gen_slim.py zeroes both). */
static int tg_import_dust(tg_sim_t *slim, const tr_tick_sim_t *sim, char *msg, int len)
{
    const tr_ck_value_t *pool = real_dust_pool(sim);
    int32_t i;
    slim->gore_count = real_gore_count(sim);
    if (!pool)
        return 0;
    for (i = 0; i < pool->n && i < 6000; i++) {
        real_dust_t r;
        real_dust_get(&pool->u.seq.items[i], &r);
        if (!r.active)
            continue;
        /* arena_dust.h tg_dust_type_ported */
        if (i >= TG_DUST_CAP || (r.type != 0 && r.type != 2 && r.type != 4 && r.type != 5 && r.type != 32 && r.type != 33 && r.type != 34 && r.type != 250
                                    && !(r.type >= 98 && r.type <= 105)) || r.fade_in != 0.0f) {
            snprintf(msg, len, "dust[%d] type %d not importable", i, r.type);
            return 1;
        }
        slim->dust[i].active = 1;
        slim->dust[i].type = (int16_t)r.type;
        slim->dust[i].no_gravity = (uint8_t)(r.no_gravity != 0);
        slim->dust[i].px = r.px;
        slim->dust[i].py = r.py;
        slim->dust[i].vx = r.vx;
        slim->dust[i].vy = r.vy;
        slim->dust[i].scale = r.scale;
        slim->dust[i].alpha = (int16_t)r.alpha;
        slim->dust_hi = i + 1;
    }
    return 0;
}

/* Main.sign's non-null slots (index, x, y) in index order, for
 * Sign.ReadSign in the long-distance sign hover (arena_player_full.h
 * read_sign_no_create). The arena never places or kills a sign. */
static int tg_import_signs(tg_sim_t *slim, const tr_tick_sim_t *sim, char *msg, int len)
{
    const tr_ck_section_t *sec = &sim->ck->bin_section[3];
    const tr_ck_value_t *arr = NULL;
    int32_t f, k;
    for (f = 0; f < sec->field_count; f++)
        if (sec->fields[f].name && !strcmp(sec->fields[f].name, "Main.sign"))
            arr = &sec->fields[f].value;
    slim->sign_n = 0;
    if (arr && arr->kind == TR_CK_KIND_NULL)
        return 0; /* chest.c sign_read: no sign array, no sign */
    if (!arr || arr->kind != TR_CK_KIND_ARRAY) {
        snprintf(msg, len, "Main.sign missing");
        return 1;
    }
    for (k = 0; k < arr->n && k < 1000; k++) {
        const tr_ck_value_t *o = &arr->u.seq.items[k];
        int32_t q, x = INT32_MIN, y = INT32_MIN;
        while (o->kind == TR_CK_KIND_NULLABLE && o->u.inner) /* chest.c unwrap_obj */
            o = o->u.inner;
        if (o->kind != TR_CK_KIND_OBJECT)
            continue;
        for (q = 0; q < o->n; q++) {
            const char *nm = o->u.object.names[q];
            if (!nm || o->u.object.fields[q].kind != TR_CK_KIND_I32)
                continue;
            if (!strcmp(nm, "x"))
                x = o->u.object.fields[q].u.i32;
            else if (!strcmp(nm, "y"))
                y = o->u.object.fields[q].u.i32;
        }
        if (slim->sign_n >= TG_SIGN_CAP) {
            snprintf(msg, len, "more than %d signs", TG_SIGN_CAP);
            return 1;
        }
        slim->sign_k[slim->sign_n] = k;
        slim->sign_xy[slim->sign_n][0] = x;
        slim->sign_xy[slim->sign_n][1] = y;
        slim->sign_n++;
    }
    return 0;
}

/* The slim's tile collision reads the worldgen dump tileSolid /
 * tileSolidTop (gen_device.py, collision_tile.c); the port reads the live
 * Main tables. They differ for a few types (gemsparks); no tile of such a
 * type may be in the world. */
static int tg_check_solid_tables(const tr_tick_sim_t *sim, char *msg, int len)
{
    const tr_world_t *w = &sim->ck->world;
    static uint8_t bad[699];
    int32_t t, x, y, nbad = 0;
    for (t = 0; t < 699; t++) {
        bad[t] = (uint8_t)((sim->world.tile_solid[t] != 0) != (tr_worldgen_tbl_solid(t) != 0)
                           || (sim->world.tile_solid_top[t] != 0) != (tr_worldgen_tbl_solid_top(t) != 0));
        nbad += bad[t];
    }
    if (!nbad)
        return 0;
    for (x = 0; x < w->width; x++)
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);
            uint16_t ty = w->tile_type[id];
            if ((w->state[id].bits & TR_STATE_ACTIVE) && ty < 699 && bad[ty]) {
                snprintf(msg, len, "tile %d at %d,%d: live tileSolid differs from the dump", (int)ty, x, y);
                return 1;
            }
        }
    return 0;
}

/* arena_player_full.h tr_player_chest_check_long: every chest tile's
 * top-left (types 21 and 467) has a Main.chest entry with an empty name,
 * so the long-distance hover finds it and clears the icon. A world where
 * one is missing or named is refused. */
static int tg_check_chests(const tr_tick_sim_t *sim, char *msg, int len)
{
    const tr_world_t *w = &sim->ck->world;
    const tr_ck_section_t *sec = &sim->ck->bin_section[3];
    const tr_ck_value_t *arr = NULL;
    static int32_t keys[8000];
    static uint8_t named[8000];
    int32_t f, k, n = 0, x, y;
    for (f = 0; f < sec->field_count; f++)
        if (sec->fields[f].name && !strcmp(sec->fields[f].name, "Main.chest"))
            arr = &sec->fields[f].value;
    if (arr && arr->kind == TR_CK_KIND_ARRAY) {
        for (k = 0; k < arr->n && n < 8000; k++) {
            const tr_ck_value_t *o = &arr->u.seq.items[k];
            int32_t q, cx = INT32_MIN, cy = INT32_MIN, nm = 0;
            while (o->kind == TR_CK_KIND_NULLABLE && o->u.inner)
                o = o->u.inner;
            if (o->kind != TR_CK_KIND_OBJECT)
                continue;
            for (q = 0; q < o->n; q++) {
                const char *fn = o->u.object.names[q];
                const tr_ck_value_t *fv = &o->u.object.fields[q];
                if (!fn)
                    continue;
                if (!strcmp(fn, "x") && fv->kind == TR_CK_KIND_I32)
                    cx = fv->u.i32;
                else if (!strcmp(fn, "y") && fv->kind == TR_CK_KIND_I32)
                    cy = fv->u.i32;
                else if (!strcmp(fn, "name") && fv->kind == TR_CK_KIND_STRING && fv->u.str.len > 0)
                    nm = 1;
            }
            keys[n] = cx * 2048 + cy;
            named[n] = (uint8_t)nm;
            n++;
        }
    }
    for (x = 0; x < w->width; x++)
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);
            uint16_t t = w->tile_type[id];
            int found = 0;
            if (!(w->state[id].bits & TR_STATE_ACTIVE) || (t != 21 && t != 467)
                || w->state[id].frame_x % 36 != 0 || w->state[id].frame_y % 36 != 0)
                continue;
            for (k = 0; k < n; k++)
                if (keys[k] == x * 2048 + y) {
                    found = 1 + named[k];
                    break;
                }
            if (found != 1) {
                snprintf(msg, len, "chest at %d,%d: %s", x, y, found ? "named" : "no Main.chest entry");
                return 1;
            }
        }
    return 0;
}

/* arena_world_player.h tg_wf_src_build (the slim headers are C++). */
static int32_t tg_wf_src_build(const tr_world_t *w, int32_t *out)
{
    int32_t n = 0, x, y;
    for (x = 0; x < w->width; x++)
        for (y = 0; y < w->height; y++) {
            const tr_tile_state_t *st = &w->state[(size_t)x * (size_t)w->height + (size_t)y];
            if ((st->bits & TR_STATE_ACTIVE) && (st->bits & TR_STATE_HALF_BLOCK)) {
                if (out)
                    out[n] = x * 2048 + y;
                n++;
            }
        }
    return n;
}

static int tg_import_all(tg_sim_t *slim, const tr_tick_sim_t *sim, char *msg, int len)
{
    int import_rc;
    if (tg_check_solid_tables(sim, msg, len) || tg_check_chests(sim, msg, len))
        return 1;

    if (tg_import(slim, sim, msg, len) || tg_import_signs(slim, sim, msg, len))
        return 1;
    import_rc = tg_import_dust(slim, sim, msg, len);
    slim->tgs_game_mode = tr_main_game_mode(sim);
    return import_rc;
}

/* First slim dust slot that differs from the real pool; 0 when equal. */
static int tg_compare_dust(const tg_sim_t *slim, const tr_tick_sim_t *sim, char *msg, int len)
{
    const tr_ck_value_t *pool = real_dust_pool(sim);
    int32_t i;
    int32_t gores = real_gore_count(sim);
    if (gores != slim->gore_count) {
        snprintf(msg, len, "gore count real %d slim %d", gores, slim->gore_count);
        return 1;
    }
    if (!pool)
        return 0;
    for (i = 0; i < pool->n && i < 6000; i++) {
        real_dust_t r;
        const tg_dust_t *d = i < TG_DUST_CAP ? &slim->dust[i] : NULL;
        real_dust_get(&pool->u.seq.items[i], &r);
        if (!r.active && (!d || !d->active))
            continue;
        /* Grass tile dust picks 0 or 2 from WorldGen._genRand, which the
         * real world phase's liquid update also draws (the arena runs no
         * liquid); 0 and 2 have no NewDust or UpdateDust arms, so they
         * behave alike. */
        int same_type = d && (r.type == d->type
                              || ((r.type == 0 || r.type == 2) && (d->type == 0 || d->type == 2)));
        if (!d || r.active != d->active || !same_type || r.no_gravity != d->no_gravity
            || r.px != d->px || r.py != d->py || r.vx != d->vx || r.vy != d->vy
            || r.scale != d->scale || r.alpha != d->alpha) {
            snprintf(msg, len, "dust[%d] real a%d t%d (%.9g,%.9g) s%.9g slim a%d t%d (%.9g,%.9g) s%.9g",
                     i, r.active, r.type, (double)r.px, (double)r.py, (double)r.scale,
                     d ? d->active : -1, d ? d->type : -1, d ? (double)d->px : 0.0,
                     d ? (double)d->py : 0.0, d ? (double)d->scale : 0.0);
            return 1;
        }
    }
    return 0;
}

#ifdef TG_LIGHT_OBS
#include "terraria/light.h"
/* arena_obs_px.h over the real tick's light map (light.c GetColor). */
enum { PX_W = 64, PX_H = 36, PX_C = 7, PX_N = PX_W * PX_H * PX_C };
int tg_host_obs_px(const tg_sim_t *sim, float *out);
void tg_host_light_at(const tg_sim_t *sim, int32_t x, int32_t y, float *rgb);

static int px_covers(float px, float py, int32_t w, int32_t h, int32_t x, int32_t y)
{
    float tx = (float)(x * 16), ty = (float)(y * 16);
    return px < tx + 16.0f && px + (float)w > tx && py < ty + 16.0f && py + (float)h > ty;
}

static void real_obs_px(const tr_tick_sim_t *sim, float *out)
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int32_t cx = tr_f32_to_i32((p->position.x + (float)p->width * 0.5f) / 16.0f);
    int32_t cy = tr_f32_to_i32((p->position.y + (float)p->height * 0.5f) / 16.0f);
    int32_t x0 = cx - PX_W / 2, y0 = cy - PX_H / 2, i, j, k;
    for (j = 0; j < PX_H; j++) {
        for (i = 0; i < PX_W; i++) {
            float *o = out + ((size_t)j * PX_W + (size_t)i) * PX_C;
            int32_t x = x0 + i, y = y0 + j;
            tr_light_vec3_t c = tr_light_get_color(sim, x, y);
            float lum = (c.x + c.y + c.z) / 3.0f, tile = 0.0f, wall = 0.0f;
            float npc = 0.0f, fproj = 0.0f, hproj = 0.0f, plr = 0.0f;
            if (lum > 1.0f)
                lum = 1.0f;
            if (x >= 0 && y >= 0 && x < w->width && y < w->height) {
                size_t id = tr_tile_id(w, x, y);
                uint32_t bits = w->state[id].bits;
                if ((bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED))
                    tile = (float)(w->tile_type[id] + 1);
                wall = (float)w->wall_type[id];
            }
            for (k = 0; k < sim->npc_count; k++) {
                const tr_tick_npc_t *n = &sim->npcs[k];
                if (n->active && !n->friendly && n->life_max > 0
                    && px_covers(n->position.x, n->position.y, n->width, n->height, x, y)) {
                    float f = (float)n->life / (float)n->life_max;
                    if (f > npc)
                        npc = f;
                }
            }
            for (k = 0; k < sim->projectile_count; k++) {
                const tr_tick_projectile_t *q = &sim->projectiles[k];
                if (q->active && px_covers(q->position.x, q->position.y, q->width, q->height, x, y)) {
                    if (q->friendly)
                        fproj = 1.0f;
                    if (q->hostile)
                        hproj = 1.0f;
                }
            }
            if (px_covers(p->position.x, p->position.y, p->width, p->height, x, y))
                plr = 1.0f;
            o[0] = 0.44f * lum;
            o[1] = tile;
            o[2] = wall;
            o[3] = npc;
            o[4] = fproj;
            o[5] = hproj;
            o[6] = plr;
        }
    }
}

/* The slim light map (computed from the recorded Scan and Blur,
 * arena_light.h) and pixel observation against the real ones, over the
 * observation window. */
static int tg_compare_light(const tg_sim_t *slim, const tr_tick_sim_t *sim, char *msg, int len)
{
    static float a[PX_N], b[PX_N];
    const tr_tick_player_t *p = &sim->players[0];
    int32_t cx = tr_f32_to_i32((p->position.x + (float)p->width * 0.5f) / 16.0f);
    int32_t cy = tr_f32_to_i32((p->position.y + (float)p->height * 0.5f) / 16.0f);
    int32_t x, y;
    int k;
    if (tg_host_obs_px(slim, a)) {
        snprintf(msg, len, "light: unported tile light in the slim scan");
        return 1;
    }
    for (x = cx - PX_W / 2; x < cx + PX_W / 2; x++)
        for (y = cy - PX_H / 2; y < cy + PX_H / 2; y++) {
            tr_light_vec3_t r = tr_light_get_color(sim, x, y);
            float sl[3];
            tg_host_light_at(slim, x, y, sl);
            if (memcmp(&r.x, &sl[0], 4) || memcmp(&r.y, &sl[1], 4) || memcmp(&r.z, &sl[2], 4)) {
                snprintf(msg, len, "light %d,%d real %.9g,%.9g,%.9g slim %.9g,%.9g,%.9g", x, y,
                         (double)r.x, (double)r.y, (double)r.z, (double)sl[0], (double)sl[1],
                         (double)sl[2]);
                return 1;
            }
        }
    real_obs_px(sim, b);
    for (k = 0; k < PX_N; k++)
        if (memcmp(&a[k], &b[k], sizeof(float))) {
            snprintf(msg, len, "obs_px[%d] slim %.9g real %.9g", k, (double)a[k], (double)b[k]);
            return 1;
        }
    return 0;
}
#endif

/* The slim's tiles (shared copy plus the env's overlay, arena_dev.h) against
 * the real world. Per tick: every overlay record and a window around the
 * player; at a clean episode end: the whole world without liquid (the real
 * tick settles far liquid the arena does not model). Liquid compares amount
 * and type: the skip and checking flags are the liquid simulator's own
 * bookkeeping (Liquid.UpdateLiquid), which the arena does not run. */
static int tile_differs(const tg_sim_t *slim, const tr_world_t *rw, size_t id, int liquid, char *msg,
                        int len)
{
    const tr_world_t *sw = &slim->tiles.world;
    const tg_tile_ov_t *o = NULL;
    uint16_t tt, wt;
    tr_liquid_t lq;
    uint8_t vis, rvis;
    tr_tile_state_t st;
    int32_t k;
    for (k = 0; k < slim->tiles.n; k++)
        if (slim->tiles.e[k].id == (uint32_t)id)
            o = &slim->tiles.e[k];
    tt = o ? o->tile_type : sw->tile_type[id];
    wt = o ? o->wall_type : sw->wall_type[id];
    lq = o ? o->liquid : sw->liquid[id];
    vis = o ? o->visibility : (sw->visibility ? sw->visibility[id] : 0);
    st = o ? o->state : sw->state[id];
    rvis = rw->visibility ? rw->visibility[id] : 0;
    if (o) {
        /* An edited tile's frame variant (TileFrame's genRand.Next(0, 3):
         * frameX and the frame number bits) comes from WorldGen._genRand,
         * which the real tick's Liquid.UpdateLiquid also draws and the
         * arena does not run; the variant is drawing only. */
        const uint32_t fn = UINT32_C(0x00006000);
        if (tt == rw->tile_type[id] && (st.bits & ~fn) == (rw->state[id].bits & ~fn))
            st = rw->state[id]; /* frame number and the frame it picks */
    }
    if (tt != rw->tile_type[id] || wt != rw->wall_type[id]
        || (liquid && (lq.amount != rw->liquid[id].amount
                       || (lq.flags & TR_LIQUID_TYPE_MASK) != (rw->liquid[id].flags & TR_LIQUID_TYPE_MASK)))
        || vis != rvis || st.bits != rw->state[id].bits
        || st.frame_x != rw->state[id].frame_x || st.frame_y != rw->state[id].frame_y) {
        snprintf(msg, len,
                 "tile %d,%d (overlay %d) type %u/%u wall %u/%u liquid %u.%u/%u.%u bits %08x/%08x "
                 "frame %d,%d/%d,%d",
                 (int)(id / (size_t)rw->height), (int)(id % (size_t)rw->height), o != NULL, tt,
                 rw->tile_type[id], wt, rw->wall_type[id], lq.amount, lq.flags, rw->liquid[id].amount,
                 rw->liquid[id].flags, st.bits, rw->state[id].bits, st.frame_x, st.frame_y,
                 rw->state[id].frame_x, rw->state[id].frame_y);
        return 1;
    }
    return 0;
}

static int tg_compare_tiles(const tg_sim_t *slim, const tr_tick_sim_t *sim, int full, char *msg, int len)
{
    const tr_world_t *rw = &sim->ck->world;
    int32_t k, x, y, x0, x1, y0, y1;
    for (k = 0; k < slim->tiles.n; k++)
        if (tile_differs(slim, rw, slim->tiles.e[k].id, 1, msg, len))
            return 1;
    if (full) {
        size_t id, n = (size_t)rw->width * (size_t)rw->height;
        for (id = 0; id < n; id++)
            if (tile_differs(slim, rw, id, 0, msg, len))
                return 1;
        return 0;
    }
    x = tr_f32_to_i32(sim->players[0].position.x / 16.0f);
    y = tr_f32_to_i32(sim->players[0].position.y / 16.0f);
    x0 = x - 64 < 0 ? 0 : x - 64;
    x1 = x + 64 > rw->width ? rw->width : x + 64;
    y0 = y - 40 < 0 ? 0 : y - 40;
    y1 = y + 40 > rw->height ? rw->height : y + 40;
    for (x = x0; x < x1; x++)
        for (y = y0; y < y1; y++)
            if (tile_differs(slim, rw, tr_tile_id(rw, x, y), 1, msg, len))
                return 1;
    return 0;
}

static int real_tick(tr_tick_sim_t *sim, const int32_t *a)
{
    return te_tick(sim, a);
}

/* Scripted hunter with noise: walk toward the nearest monster, stab at it
 * when close, jump when stuck. Covers spawn, chase and kill paths. */
static void hunt_action(const tr_tick_sim_t *sim, int32_t *a, unsigned *rs)
{
    const tr_tick_player_t *p = &sim->players[0];
    float cx = p->position.x + (float)p->width * 0.5f;
    float best = 1e18f;
    float bdx = 0.0f;
    int32_t i;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float dx;
        float dy;
        if (!is_monster(n))
            continue;
        dx = n->position.x + (float)n->width * 0.5f - cx;
        dy = n->position.y + (float)n->height * 0.5f - (p->position.y + (float)p->height * 0.5f);
        if (dx * dx + dy * dy < best) {
            best = dx * dx + dy * dy;
            bdx = dx;
        }
    }
    a[0] = best > 1e17f ? (int32_t)(rand_r(rs) % 3) : (bdx < -20.0f ? 1 : (bdx > 20.0f ? 2 : 0));
    a[1] = (p->velocity.x == 0.0f && a[0] != 0) || rand_r(rs) % 10 == 0;
    a[2] = best < 60.0f * 60.0f ? (int32_t)(rand_r(rs) % 4 != 0) : (int32_t)(rand_r(rs) % 8 == 0);
    a[3] = rand_r(rs) % 5 == 0 ? (int32_t)(rand_r(rs) % 8) : 8;
    a[4] = 0;
    a[5] = 0;
}

static void random_action(int32_t *a, unsigned *rs)
{
    a[0] = (int32_t)(rand_r(rs) % 3);
    a[1] = (int32_t)(rand_r(rs) % 2);
    a[2] = (int32_t)(rand_r(rs) % 2);
    a[3] = (int32_t)(rand_r(rs) % 9);
    a[4] = 0;
    a[5] = 0;
}

static int g_sandstorm; /* --sandstorm 1: start every episode in a sandstorm */

static int export_blob(const char *path, tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck)
{
    tg_sim_t *slim = calloc(1, sizeof(*slim));
    char msg[256];
    FILE *f;
    int32_t hdr[8];
    long shared_at;
    long shared_end;
    tr_world_t *w = &ck->world;
    size_t n;
    if (!slim || tg_import_all(slim, sim, msg, sizeof(msg))) {
        fprintf(stderr, "import failed: %s\n", slim ? msg : "oom");
        return 1;
    }
    /* The arena options travel in the blob (gpu_parity runs them as given;
     * the trainer's fence / fence_x keys override the fence). */
    slim->fence_tiles = g_fence;
    slim->fence_x = g_fence_x;
    slim->god = g_god;
    f = fopen(path, "wb");
    if (!f)
        return 1;
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = PB_MAGIC;
    hdr[1] = PB_VERSION;
    hdr[2] = (int32_t)sizeof(tg_sim_t);
    hdr[3] = w->width;
    hdr[4] = w->height;
    hdr[5] = PB_OPTS;
    fwrite(hdr, sizeof(hdr), 1, f);
    /* Pointers in the slim sim are rebound by the loader. */
    slim->ck = NULL;
    memset(&slim->tiles, 0, sizeof(slim->tiles));
    fwrite(slim, sizeof(*slim), 1, f);
    shared_at = ftell(f);
    tg_export_shared(f, sim);
    shared_end = ftell(f);
    n = (size_t)w->width * (size_t)w->height;
    if (w->visibility) {
        /* The GPU world has no visibility array (terraria.cu zeroes one):
         * no tile or wall may be painted invisible or fullbright. */
        size_t k;
        for (k = 0; k < n; k++)
            if (w->visibility[k]) {
                fprintf(stderr, "export: tile %zu has visibility bits %u\n", k, w->visibility[k]);
                fclose(f);
                free(slim);
                return 1;
            }
    }
    fwrite(w->tile_type, sizeof(uint16_t), n, f);
    fwrite(w->wall_type, sizeof(uint16_t), n, f);
    fwrite(w->liquid, sizeof(tr_liquid_t), n, f);
    fwrite(w->state, sizeof(tr_tile_state_t), n, f);
    {
        /* Version 2: the item def rows. int32 count, int32 pad, int16
         * index[TG_ITEM_TYPES], tg_item_def_t rows[count]. */
        int32_t cnt[2] = {TG_N_ITEM_DEFS, 0};
        fwrite(cnt, sizeof(cnt), 1, f);
        fwrite(g_item_def_index, sizeof(g_item_def_index), 1, f);
        fwrite(g_item_defs, sizeof(g_item_defs), 1, f);
    }
    {
        /* Version 3: pad to 16, then Main.player[255] (player_ext). */
        static const char z[16];
        long at = ftell(f);
        if (at % 16)
            fwrite(z, 1, (size_t)(16 - at % 16), f);
        fwrite(&g_player_ext, sizeof(g_player_ext), 1, f);
    }
    fclose(f);
    fprintf(stderr, "export %s: sim %zu bytes, shared %ld bytes, world %dx%d\n", path,
            sizeof(tg_sim_t), shared_end - shared_at, w->width, w->height);
    free(slim);
    return 0;
}

/* One episode record from a child (see the summary below). */
typedef struct {
    char text[800];
    int ep;
    size_t idx;
} pa_line;

static int pa_line_episode(const char *buf)
{
    int ep = -1;
    if (buf[0] == 'P')
        sscanf(buf, "P %d", &ep);
    else
        sscanf(buf, "%*ld %*lf %*lf %*c %d", &ep);
    return ep;
}

static int pa_line_cmp(const void *a, const void *b)
{
    const pa_line *x = a, *y = b;
    if (x->ep != y->ep)
        return x->ep < y->ep ? -1 : 1;
    return x->idx < y->idx ? -1 : x->idx > y->idx;
}

int main(int argc, char **argv)
{
    const char *input = TE_DEFAULT_SCENARIO;
    const char *export_path = NULL;
    const char *policy = "mix";
    int episodes = 16;
    int steps = 1000;
    int seed0 = 1;
    int verbose = 0;
    int phase_mode = 0;
    const char *weights = NULL;
    int hidden = 0;
    int layers = 0;
    int mismatch_kinds = 0;
    int jobs = 1;
    int running = 0;
    void *mem;
    tr_tick_sim_t *sim;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    char err[512];
    int i;
    int fds[2];
    long total_ticks = 0;
    int clean = 0;
    int died = 0;
    int n_ss_r = 0, n_ss_s = 0, n_wp_r = 0, n_wp_s = 0;
    double slim_s = 0.0;
    double real_s = 0.0;

    for (i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--episodes")) episodes = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--steps")) steps = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--seed0")) seed0 = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--policy")) policy = argv[i + 1];
        else if (!strcmp(argv[i], "--input")) input = argv[i + 1];
        else if (!strcmp(argv[i], "--export")) export_path = argv[i + 1];
        else if (!strcmp(argv[i], "--verbose")) verbose = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--phases")) phase_mode = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--fence")) g_fence = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--fence-x")) g_fence_x = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--sandstorm")) g_sandstorm = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--liquid")) g_liquid = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--god")) g_god = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--battle")) g_battle = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--king")) g_king = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--boss")) { g_boss = atoi(argv[i + 1]); g_king = g_boss > 0; }
        else if (!strcmp(argv[i], "--king-life")) g_king_life = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--waterfall")) g_waterfall = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--spawns")) g_spawns = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--player-full")) g_player_full = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--client")) g_client = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--slim")) g_slim = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--rngtrace")) g_rngtrace = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--dust-stats")) g_dust_stats = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--weights")) weights = argv[i + 1];
        else if (!strcmp(argv[i], "--hidden")) hidden = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--layers")) layers = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--jobs")) jobs = atoi(argv[i + 1]) < 1 ? 1 : atoi(argv[i + 1]);
        else { fprintf(stderr, "unknown %s\n", argv[i]); return 2; }
    }
    if (weights) {
        char e2[256];
        if (en_load(&g_net, weights, TE_OBS, k_pa_sizes, 4, hidden, layers, 8, EN_BF16, e2, sizeof(e2))) {
            fprintf(stderr, "weights: %s\n", e2);
            return 1;
        }
        g_use_net = 1;
        policy = "net";
    }
    mem = malloc(TE_ARENA);
    sim = calloc(1, sizeof(*sim));
    if (!mem || !sim)
        return 1;
    tr_ck_arena_init(&arena, mem, TE_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    if (tr_tick_checkpoint_load(input, &arena, &ck, err, sizeof(err)) != TR_CK_OK) {
        fprintf(stderr, "load failed %s\n", err);
        return 1;
    }
    if (tr_tick_sim_load(sim, &ck) != TR_TICK_OK)
        return 1;
    g_tile_updates = 0;
    g_arena = 1;
    {
        /* arena_player_full.h tg_buff_arena / tg_buff_debuff: the slim's
         * AddBuff and UpdateBuffs assume these flags of the hellstone buff
         * table. */
        static const int32_t arena_buffs[] = {13, 86, 87, 89, 146, 157, 158, 215, 350, 33};
        size_t q;
        int bad = 0;
        for (q = 0; q < sizeof(arena_buffs) / sizeof(arena_buffs[0]); q++) {
            int row = tr_buff_find(arena_buffs[q]);
            if (row < 0 || tr_buff_sets_time_left_does_not_decrease(row)
                || tr_buff_main_debuff(row) != (arena_buffs[q] != 13)
                || tr_buff_sets_is_fed_state(row)
                || (arena_buffs[q] != 33 && tr_buff_sets_longer_expert_debuff(row))
                || tr_buff_main_light_pet(row)
                || tr_buff_main_vanity_pet(row) || tr_buff_main_melee_buff(row)) {
                fprintf(stderr, "buff %d breaks the slim's arena buff assumptions (row %d tl %d db %d fed %d lp %d vp %d mb %d)\n",
                        arena_buffs[q], row, row < 0 ? -1 : tr_buff_sets_time_left_does_not_decrease(row),
                        row < 0 ? -1 : tr_buff_main_debuff(row), row < 0 ? -1 : tr_buff_sets_is_fed_state(row),
                        row < 0 ? -1 : tr_buff_main_light_pet(row), row < 0 ? -1 : tr_buff_main_vanity_pet(row),
                        row < 0 ? -1 : tr_buff_main_melee_buff(row));
                bad = 1;
            }
        }
        /* arena_combat.h tg_c_combat_npc: counted toward banners. */
        {
            /* Mirror of tg_c_combat_npc (the slim headers are C++). */
            static const int32_t combat_npcs[] = {1, 61, 69, 224, 225, 50, 4, 5, 2, 190, 191, 192, 193, 194,
                                                  3, 132, 186, 187, 188, 189, 200, 590, 53, 536,
                                                  223, 13, 14, 15};
            size_t ci;
            for (ci = 0; ci < sizeof(combat_npcs) / sizeof(combat_npcs[0]); ci++) {
                int32_t t = combat_npcs[ci];
                int32_t banner;
                if (tr_item_npc_to_banner(t) > 0
                    && (tr_npc_sets_projectile_npc(t)
                        || tr_npc_sets_positive_npctypes_excluded_from_death_tally(t))) {
                    fprintf(stderr, "npc %d is excluded from the death tally\n", t);
                    bad = 1;
                }
                /* The banner item needs a def row (NewItem every KillsToBanner kills). */
                banner = tr_item_npc_to_banner(t);
                if (banner > 0) {
                    int32_t item = tr_item_banner_to_item(banner);
                    size_t k;
                    for (k = 0; k < (size_t)TG_N_ITEM_DEFS; k++)
                        if (k_item_def_types[k] == item)
                            break;
                    if (k == (size_t)TG_N_ITEM_DEFS) {
                        fprintf(stderr, "npc %d banner item %d has no def row\n", t, item);
                        bad = 1;
                    }
                }
            }
        }
        if (bad)
            return 1;
    }
    {
        /* arena_player_full.h tr_tick_player_update_equips is a no-op: the
         * player's armor, accessory and vanity slots must be empty (they
         * now add defense and attack speed, equips.c). */
        const tr_ck_value_t *pl = ck.players.count > 0 ? &ck.players.objects[0] : NULL;
        int32_t f, k, q;
        for (f = 0; pl && pl->kind == TR_CK_KIND_OBJECT && f < pl->n; f++) {
            const tr_ck_value_t *arr = &pl->u.object.fields[f];
            if (!pl->u.object.names[f] || strcmp(pl->u.object.names[f], "armor") != 0
                || arr->kind != TR_CK_KIND_ARRAY)
                continue;
            for (k = 0; k < arr->n; k++) {
                const tr_ck_value_t *it = &arr->u.seq.items[k];
                for (q = 0; it->kind == TR_CK_KIND_OBJECT && q < it->n; q++)
                    if (it->u.object.names[q] && !strcmp(it->u.object.names[q], "type")
                        && it->u.object.fields[q].u.i32 != 0) {
                        fprintf(stderr, "armor[%d] holds item %d; the slim keeps no equips\n", k,
                                it->u.object.fields[q].u.i32);
                        return 1;
                    }
            }
        }
    }
    if (te_setup(sim, &ck) < 0) {
        fprintf(stderr, "setup failed %s\n", sim->err);
        return 1;
    }
    /* The slim's own copy of the tiles: the GPU world is read-only, so a
     * tile the real tick changes (a tombstone, liquid settling) must not
     * reach the slim through shared arrays. */
    {
        size_t n = (size_t)ck.world.width * (size_t)ck.world.height;
        tr_world_t *cw = &g_host_ck.world;
        *cw = ck.world;
#define TG_DUP(f) if (ck.world.f) do { void *m_ = malloc(n * sizeof(*ck.world.f)); if (!m_) return 1; \
        memcpy(m_, ck.world.f, n * sizeof(*ck.world.f)); cw->f = (__typeof__(cw->f))m_; } while (0)
        TG_DUP(tile_type);
        TG_DUP(wall_type);
        TG_DUP(liquid);
        TG_DUP(visibility);
        TG_DUP(state);
#undef TG_DUP
    }
    g_host_ck.scene_sat = NULL;
    g_host_ck.world_owned = 1;
    {
        char pmsg[256];
        if (sim->draw_writes_0125 || sim->draw_dust_kill) {
            /* arena_player_full.h: the slim has no 0125 draw-time writes. */
            fprintf(stderr, "draw_writes_0125 / draw_dust_kill are not arena modes\n");
            return 1;
        }
        if (sim->server_particles) {
            fprintf(stderr, "server_particles (abort tapes) is not an arena mode\n");
            return 1;
        }
        if (sim->server_cosmetics) {
            /* arena_player_full.h tr_tick_cosmetic_server reads netMode only. */
            fprintf(stderr, "server_cosmetics (abort tapes) is not an arena mode\n");
            return 1;
        }
        if (tg_import_player(&g_player_ext, &sim->players[255], pmsg, sizeof(pmsg))) {
            fprintf(stderr, "player 255: %s\n", pmsg);
            return 1;
        }
        g_host_ck.player_ext = &g_player_ext;
    }
    {
        /* Waterfall sources (tg_wf_src_build): the guard of the slim's
         * tr_waterfall_find. */
        static int32_t *wf;
        int32_t n = tg_wf_src_build(&g_host_ck.world, NULL);
        wf = (int32_t *)malloc((size_t)(n > 0 ? n : 1) * sizeof(int32_t));
        if (!wf)
            return 1;
        tg_wf_src_build(&g_host_ck.world, wf);
        g_host_ck.wf_src = wf;
        g_host_ck.wf_src_n = n;
    }
    if (verbose) {
        /* Doors and tall gates (10, 11, 388, 389) above the cavern layer
         * within 250 tiles of the spawn column: the zombie door paths fail
         * closed (990240/990241). */
        int32_t x, y, nd = 0;
        int32_t sx = sim->world.spawn_tile_x;
        for (x = sx - 250; x <= sx + 250; x++) {
            if (x < 0 || x >= g_host_ck.world.width)
                continue;
            for (y = 0; y < g_host_ck.world.height; y++) {
                size_t id = tr_tile_id(&g_host_ck.world, x, y);
                uint16_t t = g_host_ck.world.tile_type[id];
                if ((g_host_ck.world.state[id].bits & TR_STATE_ACTIVE)
                    && (t == 10 || t == 11 || t == 388 || t == 389)) {
                    if (y < sim->world.rock_layer) {
                        if (nd < 8)
                            fprintf(stderr, "door tile %u at %d,%d\n", (unsigned)t, x, y);
                        nd++;
                    }
                }
            }
        }
        fprintf(stderr, "doors above rockLayer %d within 250 tiles of spawn x %d: %d tiles\n", (int)sim->world.rock_layer, sx, nd);
    }
    if (tg_build_item_defs(sim, g_item_defs, g_item_def_index)) {
        fprintf(stderr, "item defs failed\n");
        return 1;
    }
    g_host_ck.item_defs = g_item_defs;
    g_host_ck.item_def_index = g_item_def_index;
    if (export_path)
        return export_blob(export_path, sim, &ck);

    {
        FILE *tf = tmpfile();
        if (!tf)
            return 1;
        fds[0] = dup(fileno(tf));
        fds[1] = fileno(tf);
    }
    fflush(stdout);
    fflush(stderr);
    for (i = 0; i < episodes; i++) {
        pid_t c;
        if (running >= jobs && waitpid(-1, NULL, 0) > 0)
            running--;
        c = fork();
        if (c == 0) {
            tg_sim_t *slim = calloc(1, sizeof(*slim));
            char msg[256];
            int32_t a[6];
            unsigned rs = (unsigned)(seed0 + i) * 2654435761u;
            int hunt = !strcmp(policy, "hunt") || (!strcmp(policy, "mix") && (i & 1));
            en_ctx nctx;
            uint64_t nrng = (uint64_t)(seed0 + i) * 0x9e3779b97f4a7c15ull + 1;
            if (g_use_net) {
                if (en_ctx_init(&g_net, &nctx))
                    _exit(1);
                en_reset(&g_net, &nctx);
            }
            int32_t st;
            int32_t k;
            long ticks = 0;
            /* Episode flags (summary counts): Sandstorm.Happening and buff 194
             * (Wind Pushed) at any tick, on the port and on the slim. */
            int ss_r = 0, ss_s = 0, wp_r = 0, wp_s = 0;
            int gen_warned = 0;
            char line[600];
            struct timespec t0, t1;
            tr_rng_stream_seed(&sim->main_rand, seed0 + i);
            if (g_sandstorm) {
                /* --sandstorm 1 (parity only): a sandstorm under way at the
                 * start, on the port before the slim imports it, so Wind
                 * Pushed (buff 194, ZoneSandstorm) is compared. Wind 0.8
                 * keeps Sandstorm.HasSufficientWind true. */
                sim->world.sandstorm_happening = 1u;
                sim->world.sandstorm_time_left = 86400.0;
                sim->world.sandstorm_severity = 0.7f;
                sim->world.sandstorm_intended_severity = 0.7f;
                sim->world.wind_speed_current = 0.8f;
                sim->world.wind_speed_target = 0.8f;
            }
            sim->main_rand.verify = 0;
            sim->main_rand.calls = NULL;
            if (tg_import_all(slim, sim, msg, sizeof(msg)) && g_slim) {
                snprintf(line, sizeof(line), "E %d import %s\n", i, msg);
                goto out;
            }
            slim->ck = &g_host_ck;
            tg_host_bind_tiles(slim);
            slim->fence_tiles = g_fence;
            slim->fence_x = g_fence_x;
            slim->god = g_god;
            for (st = 0; st < steps; st++) {
                if (g_use_net) {
                    static float pobs[TE_OBS], pinfo[TE_INFO];
                    observe(sim, pobs, pinfo, 0, 0, 0);
                    en_forward(&g_net, &nctx, pobs);
                    memset(a, 0, sizeof(a));
                    en_act(&g_net, nctx.out, 0, &nrng, a);
                    a[4] = 0;
                    a[5] = 0;
                } else if (hunt)
                    hunt_action(sim, a, &rs);
                else
                    random_action(a, &rs);
                if (phase_mode) {
                    /* Phase mode: compare after every phase and resync the
                     * slim sim from the real one on a mismatch, so every
                     * phase is tested from an identical state. Lines:
                     * P ep tick phase slot field. */
                    for (k = 0; k < 4; k++) {
                        int ph;
                        ticks++;
                        for (ph = 0; ph < 14; ph++) {
                            int32_t lo = 0;
                            int32_t hi = 1;
                            int32_t sl;
                            if (ph == 5) hi = TG_NPC_CAP;
                            if (ph == 6) hi = TG_PROJECTILE_CAP;
                            if (ph == 8) hi = TG_ITEM_CAP;
                            for (sl = lo; sl < hi; sl++) {
                                int rr = real_phase(sim, ph, sl, a);
                                int rslim = tg_host_phase(slim, ph, sl, a);
                                char pl[400];
                                pl[0] = 0;
                                if (rr != TR_TICK_OK) {
                                    snprintf(line, sizeof(line), "R %d %ld real-unported %.200s\n", i, ticks, sim->err);
                                    goto out;
                                }
                                if (rslim != TG_OK)
                                    snprintf(pl, sizeof(pl), "P %d %ld %s %d slim-unported site %d\n", i, ticks,
                                             k_phase_names[ph], sl, slim->err_site);
                                else if (tg_compare(slim, sim, msg, sizeof(msg))
                                         || tg_compare_dust(slim, sim, msg, sizeof(msg))) {
                                    int it = -1;
                                    if (sscanf(msg, "item[%d]", &it) == 1 && it >= 0 && it < TG_ITEM_CAP)
                                        snprintf(pl, sizeof(pl), "P %d %ld %s %d %s (real a%d t%d s%d, slim a%d t%d s%d)\n", i, ticks,
                                                 k_phase_names[ph], sl, msg, sim->items[it].active, sim->items[it].type,
                                                 sim->items[it].stack, slim->items[it].active, slim->items[it].type,
                                                 slim->items[it].stack);
                                    else
                                        snprintf(pl, sizeof(pl), "P %d %ld %s %d %s\n", i, ticks, k_phase_names[ph], sl, msg);
                                }
                                if (pl[0]) {
                                    /* One line per distinct phase:field per episode. */
                                    static char seen[64][96];
                                    static int nseen;
                                    char key[96];
                                    int q2;
                                    const char *fp = strchr(pl + 2, ' ');
                                    fp = fp ? strchr(fp + 1, ' ') : NULL;
                                    snprintf(key, sizeof(key), "%.90s", fp ? fp + 1 : pl);
                                    if (strstr(key, " (")) *strstr(key, " (") = 0;
                                    for (q2 = 0; q2 < nseen; q2++)
                                        if (!strcmp(seen[q2], key))
                                            break;
                                    if (q2 == nseen && nseen < 64) {
                                        ssize_t wr;
                                        snprintf(seen[nseen++], sizeof(seen[0]), "%s", key);
                                        wr = write(fds[1], pl, strlen(pl));
                                        (void)wr;
                                    }
                                    tg_import_all(slim, sim, msg, sizeof(msg));
                                    slim->ck = &g_host_ck;
                                    tg_host_bind_tiles(slim);
            slim->fence_tiles = g_fence;
            slim->fence_x = g_fence_x;
            slim->god = g_god;
                                }
                            }
                        }
                    }
                    continue;
                }
                for (k = 0; k < 4; k++) {
                    int rr;
                    int rslim;
                    rt_begin(sim);
                    clock_gettime(CLOCK_MONOTONIC, &t0);
                    rr = real_tick(sim, a);
                    clock_gettime(CLOCK_MONOTONIC, &t1);
                    real_s += (double)(t1.tv_sec - t0.tv_sec) + 1e-9 * (double)(t1.tv_nsec - t0.tv_nsec);
                    if (g_dust_stats && rr == TR_TICK_OK)
                        dust_stats_tick(sim);
                    rslim = g_slim ? tg_host_tick(slim, a) : TG_OK;
                    clock_gettime(CLOCK_MONOTONIC, &t0);
                    slim_s += (double)(t0.tv_sec - t1.tv_sec) + 1e-9 * (double)(t0.tv_nsec - t1.tv_nsec);
                    ticks++;
                    {
                        int b;
                        ss_r |= sim->world.sandstorm_happening != 0;
                        for (b = 0; b < (int)(sizeof(sim->players[0].buff_type) / sizeof(sim->players[0].buff_type[0])); b++)
                            wp_r |= sim->players[0].buff_type[b] == 194;
                        if (g_slim) {
                            ss_s |= slim->world.sandstorm_happening != 0;
                            for (b = 0; b < (int)(sizeof(slim->players[0].buff_type) / sizeof(slim->players[0].buff_type[0])); b++)
                                wp_s |= slim->players[0].buff_type[b] == 194;
                        }
                    }
                    if (rr != TR_TICK_OK) {
                        snprintf(line, sizeof(line), "R %d %ld real-unported %.200s\n", i, ticks, sim->err);
                        goto out;
                    }
                    if (rslim != TG_OK) {
                        /* The active NPC types (net ids) help place the site. */
                        char nt[200];
                        int q, o = 0;
                        nt[0] = 0;
                        for (q = 0; q < slim->npc_count && o < 180; q++)
                            if (slim->npcs[q].active)
                                o += snprintf(nt + o, sizeof(nt) - (size_t)o, " %d/%d", slim->npcs[q].type,
                                              slim->npcs[q].net_id);
                        snprintf(line, sizeof(line), "U %d %ld slim-unported site %d (npcs%s)\n", i, ticks,
                                 slim->err_site, nt);
                        if (verbose) {
                            int32_t tx = slim->world.player_tile_target_x, ty = slim->world.player_tile_target_y;
                            size_t tid = tr_tile_id(&sim->ck->world, tx, ty);
                            fprintf(stderr, "U detail: tile %d active %d sign %d dead real %d slim %d life real %d slim %d\n",
                                    sim->ck->world.tile_type[tid], (sim->ck->world.state[tid].bits & TR_STATE_ACTIVE) != 0,
                                    tr_tile_sets_main_tile_sign(sim->ck->world.tile_type[tid]),
                                    sim->players[0].dead, slim->players[0].dead,
                                    sim->players[0].stat_life, slim->players[0].stat_life);
                        }
                        if (verbose)
                            fprintf(stderr, "U detail: target real %d,%d slim %d,%d mouse real %d,%d slim %d,%d "
                                    "screen real %.1f,%.1f slim %.1f,%.1f pos real %.2f,%.2f slim %.2f,%.2f\n",
                                    sim->world.player_tile_target_x, sim->world.player_tile_target_y,
                                    slim->world.player_tile_target_x, slim->world.player_tile_target_y,
                                    sim->world.mouse_x, sim->world.mouse_y, slim->world.mouse_x, slim->world.mouse_y,
                                    (double)sim->world.screen_position.x, (double)sim->world.screen_position.y,
                                    (double)slim->world.screen_position.x, (double)slim->world.screen_position.y,
                                    (double)sim->players[0].position.x, (double)sim->players[0].position.y,
                                    (double)slim->players[0].position.x, (double)slim->players[0].position.y);
                        goto out;
                    }
                    if (g_slim && te_dead(sim)) {
                        /* The death tick ends the episode: KillMe's
                         * effects (drops, tombstone, texts) never reach
                         * the policy, and the slim stops at the death
                         * itself (arena_player_full.h tr_player_kill_me),
                         * so this tick compares the player's life and
                         * death flag only. */
                        const tg_player_t *sp = &slim->players[0];
                        const tr_tick_player_t *rp = &sim->players[0];
                        if (sp->stat_life != rp->stat_life || sp->dead != rp->dead) {
                            snprintf(line, sizeof(line), "D %d %ld death life real %d slim %d dead real %d slim %d\n",
                                     i, ticks, rp->stat_life, sp->stat_life, rp->dead, sp->dead);
                            goto out;
                        }
                        snprintf(line, sizeof(line), "C %d %ld clean died\n", i, ticks);
                        goto out;
                    }
                    if (g_slim && te_king_gone(sim)) {
                        /* The boss's last part died or left this tick: the
                         * envs end the episode at the tick (tick_env,
                         * real_eval, terraria.cu), so the step's remaining
                         * ticks (the meteor of downedBoss2) never run. */
                        if (tg_compare(slim, sim, msg, sizeof(msg)))
                            snprintf(line, sizeof(line), "D %d %ld %s\n", i, ticks, msg);
                        else
                            snprintf(line, sizeof(line), "C %d %ld clean king gone\n", i, ticks);
                        goto out;
                    }
                    if (g_slim && verbose && !gen_warned
                        && slim->gen_rand.draw_count != sim->gen_rand.draw_count) {
                        /* gen_rand is not compared (tg_compare); report its
                         * first drift here (WorldGen.genRand: Liquid,
                         * KillTile_MakeTileDust). */
                        fprintf(stderr, "gen_rand drift at tick %ld: slim draws %llu real %llu\n", ticks,
                                (unsigned long long)slim->gen_rand.draw_count,
                                (unsigned long long)sim->gen_rand.draw_count);
                        gen_warned = 1;
                    }
                    if (g_slim && (tg_compare(slim, sim, msg, sizeof(msg))
                                   || tg_compare_dust(slim, sim, msg, sizeof(msg))
                                   || tg_compare_tiles(slim, sim, 0, msg, sizeof(msg))
#ifdef TG_LIGHT_OBS
                                   || tg_compare_light(slim, sim, msg, sizeof(msg))
#endif
                                   )) {
                        if (g_rngtrace && !strncmp(msg, "main_rand", 9)) {
                            static char tr[4000];
                            rt_dump(sim, tr, sizeof(tr));
                            fprintf(stderr, "rngtrace ep %d tick %ld%s\n", i, ticks, tr);
                        }
                        if (verbose) {
                            int q;
                            fprintf(stderr, "D detail: spawnRate real %d slim %d maxSpawns real %d slim %d\n",
                                    (int)sim->world.npc_spawn_rate, (int)slim->world.npc_spawn_rate,
                                    (int)sim->world.npc_max_spawns, (int)slim->world.npc_max_spawns);
                            const tr_ck_value_t *dp = real_dust_pool(sim);
                            for (q = 0; dp && q < dp->n && q < 6000; q++) {
                                real_dust_t rd;
                                real_dust_get(&dp->u.seq.items[q], &rd);
                                if (rd.active)
                                    fprintf(stderr, "D detail: real dust %d type %d pos %.1f,%.1f | slim a%d t%d\n", q,
                                            rd.type, (double)rd.px, (double)rd.py,
                                            q < TG_DUST_CAP ? slim->dust[q].active : -1,
                                            q < TG_DUST_CAP ? slim->dust[q].type : -1);
                            }
                            {
                                const tr_world_t *rw = &sim->ck->world, *sw = &g_host_ck.world;
                                int32_t xx, yy;
                                for (xx = 2340; xx < 2362; xx++)
                                    for (yy = 215; yy < 232; yy++) {
                                        size_t id = tr_tile_id(rw, xx, yy);
                                        if (rw->liquid[id].amount != sw->liquid[id].amount)
                                            fprintf(stderr, "D detail: liquid %d,%d real %u slim %u\n", xx, yy,
                                                    rw->liquid[id].amount, sw->liquid[id].amount);
                                    }
                            }
                            for (q = 0; q < TG_ITEM_CAP; q++)
                                if (slim->items[q].active || sim->items[q].active)
                                    fprintf(stderr, "D detail: item %d real a%d t%d pos %.2f,%.2f wet %d | slim a%d t%d pos %.2f,%.2f wet %d\n",
                                            q, sim->items[q].active, sim->items[q].type, (double)sim->items[q].position.x,
                                            (double)sim->items[q].position.y, sim->items[q].wet, slim->items[q].active,
                                            slim->items[q].type, (double)slim->items[q].position.x,
                                            (double)slim->items[q].position.y, slim->items[q].wet);
                            for (q = 0; q < TG_NPC_CAP; q++)
                                if (slim->npcs[q].active || sim->npcs[q].active)
                                    fprintf(stderr, "D detail: npc %d real a%d t%d pos %.2f,%.2f wet %d | slim a%d t%d pos %.2f,%.2f wet %d\n",
                                            q, sim->npcs[q].active, sim->npcs[q].type, (double)sim->npcs[q].position.x,
                                            (double)sim->npcs[q].position.y, sim->npcs[q].wet, slim->npcs[q].active,
                                            slim->npcs[q].type, (double)slim->npcs[q].position.x,
                                            (double)slim->npcs[q].position.y, slim->npcs[q].wet);
                            for (q = 0; q < TG_NPC_CAP; q++)
                                if (slim->npcs[q].active || sim->npcs[q].active)
                                    fprintf(stderr, "D detail: npc %d ai real %.9g %.9g %.9g %.9g lai %.9g %.9g %.9g %.9g life %d tl %d | "
                                            "slim %.9g %.9g %.9g %.9g lai %.9g %.9g %.9g %.9g life %d tl %d\n", q,
                                            (double)sim->npcs[q].ai[0], (double)sim->npcs[q].ai[1], (double)sim->npcs[q].ai[2],
                                            (double)sim->npcs[q].ai[3], (double)sim->npcs[q].local_ai[0],
                                            (double)sim->npcs[q].local_ai[1], (double)sim->npcs[q].local_ai[2],
                                            (double)sim->npcs[q].local_ai[3], sim->npcs[q].life, sim->npcs[q].time_left,
                                            (double)slim->npcs[q].ai[0], (double)slim->npcs[q].ai[1], (double)slim->npcs[q].ai[2],
                                            (double)slim->npcs[q].ai[3], (double)slim->npcs[q].local_ai[0],
                                            (double)slim->npcs[q].local_ai[1], (double)slim->npcs[q].local_ai[2],
                                            (double)slim->npcs[q].local_ai[3], slim->npcs[q].life, slim->npcs[q].time_left);
                            for (q = 0; q < TG_PROJECTILE_CAP; q++)
                                if (slim->projectiles[q].active || sim->projectiles[q].active)
                                    fprintf(stderr, "D detail: proj %d real a%d t%d pos %.2f,%.2f v %.3f,%.3f tl %d | "
                                            "slim a%d t%d pos %.2f,%.2f v %.3f,%.3f tl %d\n", q,
                                            sim->projectiles[q].active, sim->projectiles[q].type,
                                            (double)sim->projectiles[q].position.x, (double)sim->projectiles[q].position.y,
                                            (double)sim->projectiles[q].velocity.x, (double)sim->projectiles[q].velocity.y,
                                            sim->projectiles[q].time_left, slim->projectiles[q].active,
                                            slim->projectiles[q].type, (double)slim->projectiles[q].position.x,
                                            (double)slim->projectiles[q].position.y,
                                            (double)slim->projectiles[q].velocity.x,
                                            (double)slim->projectiles[q].velocity.y, slim->projectiles[q].time_left);
                        }
                        snprintf(line, sizeof(line), "D %d %ld %s\n", i, ticks, msg);
                        goto out;
                    }
                    if (g_slim) {
                        /* Observation: tick_env observe on the real sim
                         * (what real_eval feeds the policy) vs the slim
                         * tg_observe (what the GPU env feeds it). */
                        static float ro[TE_OBS], ri[TE_INFO], so[TE_OBS], si[TE_INFO];
                        int q;
                        observe(sim, ro, ri, 0, 0, 0);
                        tg_host_observe(slim, so, si);
                        for (q = 0; q < TE_OBS; q++)
                            if (memcmp(&ro[q], &so[q], sizeof(float))) {
                                snprintf(line, sizeof(line), "D %d %ld obs[%d] real %.9g slim %.9g\n", i,
                                         ticks, q, (double)ro[q], (double)so[q]);
                                goto out;
                            }
                    }
                    if (te_dead(sim)) {
                        /* The episode ends on death, like tick_env. */
                        snprintf(line, sizeof(line), "C %d %ld clean died\n", i, ticks);
                        goto out;
                    }
                    if (te_king_gone(sim)) {
                        /* --king 1: no King Slime left ends it too. */
                        snprintf(line, sizeof(line), "C %d %ld clean king gone\n", i, ticks);
                        goto out;
                    }
                }
            }
            if (g_slim && tg_compare_tiles(slim, sim, 1, msg, sizeof(msg)))
                snprintf(line, sizeof(line), "D %d %ld end %s\n", i, ticks, msg);
            else
                snprintf(line, sizeof(line), "C %d %ld clean\n", i, ticks);
        out:
            if (g_dust_stats)
                dust_stats_print(i, sim);
            {
                char buf[700];
                int len = snprintf(buf, sizeof(buf), "%ld %.6f %.6f %d%d%d%d %s", ticks, real_s, slim_s, ss_r, ss_s,
                                   wp_r, wp_s, line);
                ssize_t wr = write(fds[1], buf, (size_t)len);
                (void)wr;
            }
            _exit(0);
        }
        if (c > 0)
            running++;
    }
    while (running > 0 && waitpid(-1, NULL, 0) > 0)
        running--;
    {
        FILE *f;
        lseek(fds[0], 0, SEEK_SET);
        f = fdopen(fds[0], "r");
        char buf[800];
        pa_line *lines = NULL;
        size_t nl = 0, cap = 0, li;
        char fields[64][128];
        int counts[64];
        int nf = 0;
        memset(counts, 0, sizeof(counts));
        /* Children finish out of order with --jobs > 1: sort the records by
         * episode (stable), as one job writes them. */
        while (f && fgets(buf, sizeof(buf), f)) {
            if (nl == cap) {
                cap = cap ? 2 * cap : 256;
                lines = realloc(lines, cap * sizeof(*lines));
                if (!lines)
                    return 1;
            }
            snprintf(lines[nl].text, sizeof(lines[nl].text), "%s", buf);
            lines[nl].ep = pa_line_episode(buf);
            lines[nl].idx = nl;
            nl++;
        }
        if (nl)
            qsort(lines, nl, sizeof(*lines), pa_line_cmp);
        for (li = 0; li < nl; li++) {
            long t;
            double rs;
            double ss;
            char kind;
            int ep;
            long at;
            char rest[600];
            char epflags[5] = "0000";
            rest[0] = 0;
            snprintf(buf, sizeof(buf), "%s", lines[li].text);
            if (buf[0] == 'P') {
                char ph[64];
                int sl;
                char fld[300];
                int j;
                char key[128];
                fld[0] = 0;
                if (sscanf(buf, "P %d %ld %63s %d %299[^\n]", &ep, &at, ph, &sl, fld) < 4)
                    continue;
                if (verbose)
                    printf("%s", buf);
                snprintf(key, sizeof(key), "%s:%.100s", ph, fld);
                if (strstr(key, " (")) *strstr(key, " (") = 0;
                for (j = 0; j < nf; j++)
                    if (!strcmp(fields[j], key))
                        break;
                if (j == nf && nf < 64)
                    snprintf(fields[nf++], sizeof(fields[0]), "%s", key);
                if (j < 64)
                    counts[j]++;
                continue;
            }
            if (sscanf(buf, "%ld %lf %lf %4s %c %d %ld %599[^\n]", &t, &rs, &ss, epflags, &kind, &ep, &at, rest) < 7)
                continue;
            n_ss_r += epflags[0] == '1';
            n_ss_s += epflags[1] == '1';
            n_wp_r += epflags[2] == '1';
            n_wp_s += epflags[3] == '1';
            total_ticks += t;
            real_s += rs;
            slim_s += ss;
            if (verbose || kind != 'C')
                printf("ep %d %c tick %ld %s\n", ep, kind, at, rest);
            if (kind == 'C') {
                clean++;
                if (strstr(rest, "died"))
                    died++;
            } else {
                int j;
                char key[128];
                snprintf(key, sizeof(key), "%c:%.120s", kind, rest);
                for (j = 0; j < nf; j++)
                    if (!strcmp(fields[j], key))
                        break;
                if (j == nf && nf < 64)
                    snprintf(fields[nf++], sizeof(fields[0]), "%s", key);
                if (j < 64)
                    counts[j]++;
            }
        }
        printf("SUMMARY clean %d/%d died %d ticks %ld real %.1f us/tick slim %.2f us/tick", clean,
               episodes, died, total_ticks, total_ticks ? 1e6 * real_s / (double)total_ticks : 0.0,
               total_ticks ? 1e6 * slim_s / (double)total_ticks : 0.0);
        printf(" | sandstorm eps real %d slim %d, wind-pushed eps real %d slim %d", n_ss_r, n_ss_s, n_wp_r,
               n_wp_s);
        for (i = 0; i < nf; i++)
            printf(" | %s x%d", fields[i], counts[i]);
        printf("\n");
        mismatch_kinds = nf;
        free(lines);
    }
    return clean == episodes && mismatch_kinds == 0 ? 0 : 1;
}
