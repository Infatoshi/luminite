/* tick_env: a batched RL environment over the native tick.
 *
 * One process loads a format-3 checkpoint once (TE_DEFAULT_SCENARIO, the
 * base-v2 scenario, unless --input) and applies the tape tick identity
 * (pin_identity). It
 * then forks one holder per environment slot. A holder
 * never steps: it keeps the pristine state and forks an episode child,
 * so a reset is a fork, not a 0.8 s reload. Children share the loaded
 * memory copy-on-write.
 *
 * The trainer talks through one shared-memory file (version 2):
 *   header: int32 magic, version, n_envs, obs_dim, info_dim, act_dim,
 *           frame_skip, max_steps; int64 byte offsets of the actions,
 *           seeds, obs, info, done, err and steps arrays; int32 n_groups;
 *           int64 offsets of the group sync blocks and env_gen.
 *   per env: int32 action[TE_ACT], int32 seed, float obs[TE_OBS],
 *            float info[TE_INFO], int32 done, int32 err, int32 steps,
 *            uint32 env_gen, uint32 env_turn.
 *   per group (64 bytes each): uint32 gen, int32 pending, uint32 fin.
 * The envs form --groups contiguous groups (env i is in group
 * i * groups / envs) that are stepped as a whole: the trainer writes the
 * group's actions, sets pending to the group size, increments gen and
 * wakes the gen futex. Each woken env wakes two more (a wake tree, so no
 * one thread pays for the whole group), steps, and decrements pending;
 * the last one stores gen in fin and wakes the fin futex, which the
 * trainer waits on. One wake and one wait per group step replace the
 * version 1 pipes (one write per env per step). After an episode ends
 * (done set), the next step starts a fresh episode: it reports the new
 * episode's first observation and its action is ignored. The holder keeps
 * the next episode's child forked and parked on env_turn, so a reset is a
 * handoff; forking a world (copying its page tables) takes milliseconds
 * and would hold up the whole group.
 *
 * Actions: move 0 none 1 left 2 right; jump 0/1; use 0/1; aim 0-7
 * (direction, 3 tiles from the player's center) or 8 (the nearest
 * monster's center); item 0-4 (hotbar slot). A monster is an active NPC
 * that is not a town NPC, not friendly and not catchable (critters).
 * Each action is held for frame_skip ticks. A tick that fails (an
 * unported path returns UNIMPLEMENTED) ends the episode with err set.
 * Rewards are computed by the trainer from info.
 *
 * --player-full 1 (default) runs the composed, oracle-verified
 * Player.Update (sim->player_update_full, the tick_tape player_update =
 * full mode): movement, collision, NPC contact damage, ItemCheck and
 * GrabItems all happen inside the tick, driven by the same controls a tape
 * sets. --player-full 0 is the old mode: Player.Update stops at the e0
 * abort, and --locomotion 1 adds the RL movement copy after each tick.
 * An episode ends when the player dies (stat_life 0 or dead).
 *
 * --client 1 (default, with --player-full 1) runs the tick as the 0083
 * full tapes record it: a single-player client (Main.dedServ false) with
 * the client frame (src/tick/client_frame.c, LuminiteClientFrame.cs)
 * before every world update: camera, lighting phase and SceneMetrics
 * scan, weather and wind, on-screen dust. --client 0 is the dedicated
 * server identity of the earlier full tapes.
 *
 * RL-mode options (all outside the oracle-verified tick, see the comments
 * at each): --locomotion 1 (default, only with --player-full 0) moves the
 * player, which the e0 oracle never does; --tile-updates 0 freezes random
 * tile growth (Journey
 * world tile update rate 0); --arena 1 clears cuttable plants and
 * despawns critters so play stays inside ported code; --frames DIR
 * writes env 0's view as PPM frames.
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE /* syscall(SYS_futex) */

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <linux/futex.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include "terraria/client_frame.h"
#include "terraria/collision_tile.h"
#include "terraria/tick_driver.h"

enum {
    TE_MAGIC = 0x4c4d4e45, /* "ENML" */
    TE_VERSION = 2,
    TE_ACT = 6,
    TE_GRID_W = 21,
    TE_GRID_H = 15,
    TE_NPCS = 6,
    TE_ITEMS = 4,
    TE_OBS = 11 + TE_GRID_W * TE_GRID_H + TE_NPCS * 5 + TE_ITEMS * 3 + 3 + 5 + 3,
    TE_INFO = 24,
    TE_HEADER = 4096,
    TE_SYNC = 64
};

#define TE_ARENA ((size_t)3 * 1024 * 1024 * 1024)

/* The arena's standard start: the base-v2 scenario (strip 0081, NPCs with
 * real game-mode stats: the blue slime has 25 life and 7 damage). The old
 * tape-e0-v1 scenario had every NPC at lifeMax 6, damage 0. */
#ifndef TE_DEFAULT_SCENARIO
#define TE_DEFAULT_SCENARIO \
    LUMINITE_ROOT "/out/cs/statelog-dev/scen/base-v2/scenario"
#endif

/* --battle 1 with --player-full 1: a Battle Potion's buff (BuffID 13) and
 * duration (Item 300 buffTime, 7 minutes), applied at episode start. */
enum { TE_BUFF_BATTLE = 13, TE_BATTLE_TICKS = 25200 };

typedef struct {
    int32_t magic, version, n_envs, obs_dim, info_dim, act_dim, frame_skip,
        max_steps;
    int64_t off_actions, off_seeds, off_obs, off_info, off_done, off_err,
        off_steps;
    int32_t n_groups;
    int64_t off_sync, off_env_gen, off_env_turn;
} te_header;

/* One group's step handshake (see the header comment). */
typedef struct {
    uint32_t gen;
    int32_t pending;
    uint32_t fin;
} te_sync;

typedef struct {
    char input[4096];
    char shm[4096];
    int32_t envs;
    int32_t frame_skip;
    int32_t max_steps;
    int32_t groups;
} te_cfg;

static te_header *g_hdr;
static int g_locomotion = 1;
static int g_tile_updates = 1;
static int g_arena = 0;
static int g_fence = 0;
/* --fence-x X: the fence centre tile column (oracle arena.fence_x; 0 = spawn). */
static int g_fence_x = 0;
static int g_battle = 0;
static int g_king = 0;
/* --boss N: the boss arena for NPC type N (--king 1 is --boss 50). */
static int g_boss = 50;
static int g_king_life = 0;
static int g_waterfall = 1; /* 0109 is live */
static int g_spawns = 1;
/* --liquid 0: Liquid.UpdateLiquid off (oracle arena.liquid = 0). */
static int g_liquid = 1;
/* --god 1: refill the player's life after every tick, in the env and the
 * slim alike (parity coverage of long fights only; never an oracle or
 * training option). */
static int g_god = 0;
static int g_player_full = 1;
static int g_client = 1;
static char g_frames[4096];
static uint8_t *g_base;

static int32_t *env_action(int i) { return (int32_t *)(g_base + g_hdr->off_actions) + (size_t)i * TE_ACT; }
static int32_t *env_seed(int i) { return (int32_t *)(g_base + g_hdr->off_seeds) + i; }
static float *env_obs(int i) { return (float *)(g_base + g_hdr->off_obs) + (size_t)i * TE_OBS; }
static float *env_info(int i) { return (float *)(g_base + g_hdr->off_info) + (size_t)i * TE_INFO; }
static int32_t *env_done(int i) { return (int32_t *)(g_base + g_hdr->off_done) + i; }
static int32_t *env_err(int i) { return (int32_t *)(g_base + g_hdr->off_err) + i; }
static int32_t *env_steps(int i) { return (int32_t *)(g_base + g_hdr->off_steps) + i; }
static uint32_t *env_gen(int i) { return (uint32_t *)(g_base + g_hdr->off_env_gen) + i; }
static uint32_t *env_turn(int i) { return (uint32_t *)(g_base + g_hdr->off_env_turn) + i; }
static int env_group(int i) { return (int)((int64_t)i * g_hdr->n_groups / g_hdr->n_envs); }
static te_sync *group_sync(int g) { return (te_sync *)(g_base + g_hdr->off_sync + (int64_t)g * TE_SYNC); }

/* Shared (not FUTEX_PRIVATE) futexes: the words live in the MAP_SHARED
 * file the trainer maps too. */
static void futex_wait(uint32_t *w, uint32_t v)
{
    syscall(SYS_futex, w, FUTEX_WAIT, v, NULL, NULL, 0);
}

static void futex_wake(uint32_t *w, int n)
{
    syscall(SYS_futex, w, FUTEX_WAKE, n, NULL, NULL, 0);
}

/* This env's step (or episode start) for the generation it serves is
 * written: the group's last env publishes it to the trainer. */
static void te_complete(int idx)
{
    te_sync *s = group_sync(env_group(idx));
    if (__atomic_sub_fetch(&s->pending, 1, __ATOMIC_ACQ_REL) == 0) {
        __atomic_store_n(&s->fin, *env_gen(idx), __ATOMIC_RELEASE);
        futex_wake(&s->fin, 1);
    }
}

/* Block until the trainer starts this env's group past generation `seen`;
 * returns the new generation after passing the wake on. */
static uint32_t te_wait_step(int idx, uint32_t seen)
{
    te_sync *s = group_sync(env_group(idx));
    uint32_t g;
    while ((g = __atomic_load_n(&s->gen, __ATOMIC_ACQUIRE)) == seen)
        futex_wait(&s->gen, seen);
    futex_wake(&s->gen, 2);
    return g;
}

static int parse_args(te_cfg *c, int argc, char **argv)
{
    int i;
    memset(c, 0, sizeof(*c));
    snprintf(c->input, sizeof(c->input), "%s",
             TE_DEFAULT_SCENARIO);
    c->envs = 8;
    c->frame_skip = 4;
    c->max_steps = 2048;
    c->groups = 2;
    for (i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i];
        const char *v = argv[i + 1];
        if (strcmp(k, "--input") == 0)
            snprintf(c->input, sizeof(c->input), "%s", v);
        else if (strcmp(k, "--shm") == 0)
            snprintf(c->shm, sizeof(c->shm), "%s", v);
        else if (strcmp(k, "--envs") == 0)
            c->envs = (int32_t)atoi(v);
        else if (strcmp(k, "--frame-skip") == 0)
            c->frame_skip = (int32_t)atoi(v);
        else if (strcmp(k, "--max-steps") == 0)
            c->max_steps = (int32_t)atoi(v);
        else if (strcmp(k, "--groups") == 0)
            c->groups = (int32_t)atoi(v);
        else if (strcmp(k, "--locomotion") == 0)
            g_locomotion = atoi(v);
        else if (strcmp(k, "--tile-updates") == 0)
            g_tile_updates = atoi(v);
        else if (strcmp(k, "--arena") == 0)
            g_arena = atoi(v);
        else if (strcmp(k, "--fence") == 0)
            g_fence = atoi(v);
        else if (strcmp(k, "--fence-x") == 0)
            g_fence_x = atoi(v);
        else if (strcmp(k, "--battle") == 0)
            g_battle = atoi(v);
        else if (strcmp(k, "--king") == 0)
            g_king = atoi(v);
        else if (strcmp(k, "--boss") == 0) {
            g_boss = atoi(v);
            g_king = g_boss > 0;
        }
        else if (strcmp(k, "--king-life") == 0)
            g_king_life = atoi(v);
        else if (strcmp(k, "--waterfall") == 0)
            g_waterfall = atoi(v);
        else if (strcmp(k, "--spawns") == 0)
            g_spawns = atoi(v);
        else if (strcmp(k, "--liquid") == 0)
            g_liquid = atoi(v);
        else if (strcmp(k, "--god") == 0)
            g_god = atoi(v);
        else if (strcmp(k, "--player-full") == 0)
            g_player_full = atoi(v);
        else if (strcmp(k, "--client") == 0)
            g_client = atoi(v);
        else if (strcmp(k, "--frames") == 0)
            snprintf(g_frames, sizeof(g_frames), "%s", v);
        else {
            fprintf(stderr, "unknown argument %s\n", k);
            return 2;
        }
    }
    if (!c->shm[0] || c->envs < 1 || c->envs > 4096 || c->frame_skip < 1
        || c->max_steps < 1 || c->groups < 1 || c->groups > c->envs) {
        fprintf(stderr, "usage: tick_env --shm PATH [--envs N] [--groups G] [--frame-skip K] "
                        "[--max-steps S] [--input CHECKPOINT] [--locomotion 0|1] "
                        "[--tile-updates 0|1] [--arena 0|1] [--fence N] [--fence-x X] [--battle 0|1] [--king 0|1] "
                        "[--player-full 0|1] [--client 0|1] [--frames DIR]\n");
        return 2;
    }
    return 0;
}

/* LuminiteTickTape.PinTickIdentity. The aimed-tape variant nulls
 * _projectilesToInteractWith so Player.Update aborts at 21230 (an oracle
 * harness artifact that also skips movement); the env runs the full
 * Player.Update like the idle/walk/jump tapes and only sets
 * releaseUseItem so the first swing can start. */
static void pin_identity(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck)
{
    int32_t pi;
    int32_t fi;
    sim->main_rand.verify = 0;
    sim->gen_rand.verify = 0;
    sim->main_rand.calls = NULL;
    sim->gen_rand.calls = NULL;
    sim->world.ded_serv = 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    sim->world.wave_quality = 0;
    sim->world.use_heat_distortion = 0;
    sim->world.use_storm_effects = 0;
    sim->player_update_abort = 0;
    for (pi = 0; pi < sim->player_count && pi < TR_TICK_SIM_PLAYER_CAP; pi++)
        sim->players[pi].release_use_item = 1;
    for (pi = 0; pi < ck->players.count; pi++) {
        tr_ck_value_t *obj;
        if (tr_tick_player_pool_decode(ck, pi) != TR_CK_OK) {
            fprintf(stderr, "pin_identity: lazy player slot %d decode failed\n", (int)pi);
            exit(1);
        }
        obj = &ck->players.objects[pi];
        if (obj->kind != TR_CK_KIND_OBJECT)
            continue;
        for (fi = 0; fi < obj->n; fi++) {
            if (!obj->u.object.names[fi])
                continue;
            if (strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL
                && !obj->u.object.fields[fi].b) {
                obj->u.object.fields[fi].b = 1;
                ck->player_tree_edited[pi] = 1;
            }
        }
    }
    sim->scene_scan_cache = 1;
    if (g_player_full) {
        /* tick_tape player_update = full (LuminiteTickTape.PinTickIdentity):
         * the composed Player.Update and Main.showItemText off. The full
         * oracle also turns Main.ignoreErrors off, only so an exception
         * stops a tape; the env keeps the game's default (true,
         * Main.cs:533), as the e0 tapes do, so a gore's missing texture on
         * the dedicated server (Gore.cs 799) clears the gore. */
        sim->player_update_full = 1;
        sim->world.ignore_errors = 1;
        sim->world.show_item_text = 0;
    }
    /* --battle 1 (an RL arena option, off by default): NPC.SpawnNPC sees
     * Player.enemySpawns, a halved spawn rate and doubled max spawns.
     * With --player-full 1, Player.ResetEffects clears enemySpawns every
     * tick and UpdateBuffs sets it from a Battle buff, so the player
     * starts with a Battle Potion's buff (25200 ticks, longer than an
     * episode) in the first free buff slot. With --player-full 0 the tick
     * never runs ResetEffects and the flag is simply held on. */
    /* --king 1 (the King Slime arena, scenario arena-ks): NPC
     * unlockedSlimeBlueSpawn is set, so King Slime's first death does not
     * spawn the Nerdy Slime town NPC (NPC.cs 60588); the episode ends when
     * no King Slime is left (te_king_gone). */
    /* --waterfall 0|1 (default 1): the client frame's waterfall walk
     * (tick_tape key waterfall_lights; oracle strip 0109, live). */
    sim->waterfall_lights = g_waterfall ? 1 : 0;
    /* The client frame's real skies (strip 0107, tick_tape client_skies,
     * default on since 0107 is live). */
    sim->client_skies = 1;
    /* --spawns 0 (oracle strip 0112 arena.spawns = 0): no natural NPC
     * spawning (spawn_npc.c, sim->arena_no_spawns). */
    sim->arena_no_spawns = g_spawns ? 0 : 1;
    sim->arena_liquid_off = g_liquid ? 0 : 1;
    if (g_king && g_boss == 50)
        sim->world.npc_unlocked_slime_blue_spawn = 1;
    /* --king-life N: King Slime starts at N life (below lifeMax), as the
     * scenario key npc.life; the GPU env's king_life_lo/hi curriculum. */
    if (g_king && g_king_life > 0) {
        int32_t q;
        for (q = 0; q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++)
            if (sim->npcs[q].active && sim->npcs[q].type == g_boss && g_king_life < sim->npcs[q].life_max)
                sim->npcs[q].life = g_king_life;
    }
    if (g_battle) {
        for (pi = 0; pi < sim->player_count && pi < TR_TICK_SIM_PLAYER_CAP; pi++) {
            tr_tick_player_t *p = &sim->players[pi];
            if (g_player_full) {
                int32_t b;
                for (b = 0; b < (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0])); b++) {
                    if (p->buff_type[b] <= 0 || p->buff_time[b] <= 0) {
                        p->buff_type[b] = TE_BUFF_BATTLE;
                        p->buff_time[b] = TE_BATTLE_TICKS;
                        break;
                    }
                }
            } else {
                p->enemy_spawns = 1;
            }
        }
    }
}

static int is_monster(const tr_tick_npc_t *n)
{
    return n->active && !n->town_npc && !n->friendly && n->catch_item == 0
        && n->life_max > 1;
}


/* --frames <dir>: env 0 writes a PPM of the tile window around the
 * player after every step (evaluation videos). Same palette as tick_tape
 * render=; monsters are outlined red, critters yellow, the player
 * magenta. */
enum { FR_W = 96, FR_H = 54, FR_SCALE = 6 };

static void fr_tile_rgb(const tr_world_t *w, int32_t x, int32_t y, double surface,
                        uint8_t rgb[3])
{
    static const struct { uint16_t t; uint8_t r, g, b; } pal[] = {
        {0, 151, 107, 75}, {1, 128, 128, 128}, {2, 28, 216, 94},
        {3, 27, 197, 109}, {5, 151, 107, 75}, {6, 140, 101, 80},
        {7, 150, 67, 22}, {8, 185, 164, 23}, {9, 185, 194, 195},
        {19, 191, 142, 111}, {22, 98, 95, 167}, {23, 141, 137, 223},
        {25, 109, 90, 128}, {30, 170, 120, 84}, {37, 104, 86, 84},
        {40, 146, 81, 68}, {53, 186, 168, 84}, {57, 68, 68, 76},
        {59, 92, 68, 73}, {60, 143, 215, 29}, {70, 93, 127, 255},
        {147, 211, 236, 241}, {161, 144, 195, 232}, {189, 223, 255, 255}
    };
    size_t id;
    size_t k;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) {
        rgb[0] = rgb[1] = rgb[2] = 0;
        return;
    }
    id = tr_tile_id(w, x, y);
    if (w->state[id].bits & TR_STATE_ACTIVE) {
        uint16_t t = w->tile_type[id];
        uint32_t h = (uint32_t)t * 2654435761u;
        for (k = 0; k < sizeof(pal) / sizeof(pal[0]); k++) {
            if (pal[k].t == t) {
                rgb[0] = pal[k].r;
                rgb[1] = pal[k].g;
                rgb[2] = pal[k].b;
                return;
            }
        }
        rgb[0] = (uint8_t)(80 + (h >> 8) % 160);
        rgb[1] = (uint8_t)(80 + (h >> 16) % 160);
        rgb[2] = (uint8_t)(80 + (h >> 24) % 160);
        return;
    }
    if (w->liquid && w->liquid[id].amount > 0) {
        rgb[0] = 9; rgb[1] = 61; rgb[2] = 191;
        return;
    }
    if (w->wall_type[id] != 0) {
        rgb[0] = 52; rgb[1] = 44; rgb[2] = 38;
        return;
    }
    if ((double)y < surface) {
        rgb[0] = 132; rgb[1] = 170; rgb[2] = 248;
    } else {
        rgb[0] = 22; rgb[1] = 18; rgb[2] = 16;
    }
}

static void fr_box(uint8_t *img, float px, float py, float pw, float ph, float ox,
                   float oy, const uint8_t c[3])
{
    /* Outline a world-pixel rectangle; img is FR_W*FR_SCALE wide. */
    int32_t W = FR_W * FR_SCALE;
    int32_t H = FR_H * FR_SCALE;
    float s = (float)FR_SCALE / 16.0f;
    int32_t x0 = (int32_t)((px - ox) * s);
    int32_t y0 = (int32_t)((py - oy) * s);
    int32_t x1 = (int32_t)((px + pw - ox) * s);
    int32_t y1 = (int32_t)((py + ph - oy) * s);
    int32_t x;
    int32_t y;
    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) {
            if (x < 0 || y < 0 || x >= W || y >= H)
                continue;
            if (x == x0 || x == x1 || y == y0 || y == y1 || x == x0 + 1
                || x == x1 - 1 || y == y0 + 1 || y == y1 - 1)
                memcpy(img + ((size_t)y * (size_t)W + (size_t)x) * 3, c, 3);
        }
    }
}

static void write_frame(const tr_tick_sim_t *sim, const char *dir, int32_t step)
{
    static const uint8_t red[3] = {235, 40, 40};
    static const uint8_t yel[3] = {240, 220, 40};
    static const uint8_t mag[3] = {255, 40, 200};
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int32_t W = FR_W * FR_SCALE;
    int32_t H = FR_H * FR_SCALE;
    int32_t tx = (int32_t)((p->position.x + (float)p->width * 0.5f) / 16.0f) - FR_W / 2;
    int32_t ty = (int32_t)((p->position.y + (float)p->height * 0.5f) / 16.0f) - FR_H / 2;
    uint8_t *img = (uint8_t *)malloc((size_t)W * (size_t)H * 3);
    char path[4300];
    FILE *f;
    int32_t x;
    int32_t y;
    int32_t i;
    if (!img)
        return;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            fr_tile_rgb(w, tx + x / FR_SCALE, ty + y / FR_SCALE, sim->world.world_surface,
                        img + ((size_t)y * (size_t)W + (size_t)x) * 3);
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        if (!n->active)
            continue;
        fr_box(img, n->position.x, n->position.y, (float)n->width, (float)n->height,
               (float)tx * 16.0f, (float)ty * 16.0f, is_monster(n) ? red : yel);
    }
    fr_box(img, p->position.x, p->position.y, (float)p->width, (float)p->height,
           (float)tx * 16.0f, (float)ty * 16.0f, mag);
    snprintf(path, sizeof(path), "%s/f%05d.ppm", dir, (int)step);
    f = fopen(path, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", W, H);
        fwrite(img, 1, (size_t)W * (size_t)H * 3, f);
        fclose(f);
    }
    free(img);
}


/* RL locomotion. On the dedicated-server oracle Player.Update stops at
 * ManageSpecialBiomeVisuals (an NRE swallowed by Main.ignoreErrors), so the
 * verified tick never moves the local player. This step runs the movement
 * core that Player.Update would reach next, ported from Player.cs and
 * reduced to an unmounted player without wings or wind:
 * HorizontalMovement (16687), JumpMovement (17368), gravity (22325) and
 * DryCollision (19614) through the verified Collision.TileCollision and
 * SlopeCollision, plus a one-tile step-up. It is NOT oracle-verified;
 * everything else in the tick is the verified path. */
static void rl_step_up(const tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t dir = p->velocity.x < 0.0f ? -1 : (p->velocity.x > 0.0f ? 1 : 0);
    float nx;
    int32_t tx;
    int32_t ty;
    int k;
    if (dir == 0 || p->velocity.y < 0.0f)
        return;
    nx = p->position.x + p->velocity.x;
    tx = (int32_t)((nx + (float)(p->width / 2) + (float)((p->width / 2 + 1) * dir)) / 16.0f);
    ty = (int32_t)((p->position.y + (float)p->height - 1.0f) / 16.0f);
    if (tx < 1 || ty < 4 || tx >= w->width - 1 || ty >= w->height - 1)
        return;
    {
        size_t id = tr_tile_id(w, tx, ty);
        uint16_t t = w->tile_type[id];
        if (!(w->state[id].bits & TR_STATE_ACTIVE) || t >= 699
            || !sim->world.tile_solid[t] || sim->world.tile_solid_top[t])
            return;
    }
    for (k = 1; k <= 3; k++) {
        size_t id = tr_tile_id(w, tx, ty - k);
        uint16_t t = w->tile_type[id];
        if ((w->state[id].bits & TR_STATE_ACTIVE) && t < 699 && sim->world.tile_solid[t]
            && !sim->world.tile_solid_top[t])
            return;
    }
    {
        float top = (float)(ty * 16);
        float rise = p->position.y + (float)p->height - top;
        if (rise > 0.0f && rise <= 16.1f) {
            p->position.y = top - (float)p->height;
            p->step_speed = rise < 9.0f ? 1.0f : 2.0f;
        }
    }
}

static void rl_locomotion(tr_tick_sim_t *sim)
{
    tr_tick_player_t *p = &sim->players[0];
    tr_collision_ctx_t ctx;
    float acc = p->run_acceleration > 0.0f ? p->run_acceleration : 0.08f;
    float maxrun = p->max_run_speed > 0.0f ? p->max_run_speed : 3.0f;
    float slow = p->run_slowdown > 0.0f ? p->run_slowdown : 0.2f;
    float jspeed = sim->world.player_jump_speed > 0.0f ? sim->world.player_jump_speed : 5.01f;
    float grav = sim->world.player_default_gravity > 0.0f ? sim->world.player_default_gravity : 0.4f;
    float maxfall = 10.0f;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec4_t sl;

    if (!p->active || p->dead)
        return;
    /* HorizontalMovement. */
    if (p->control_left && p->velocity.x > -maxrun) {
        if (p->velocity.x > slow)
            p->velocity.x -= slow;
        p->velocity.x -= acc;
        if (p->item_animation == 0)
            p->direction = -1;
    } else if (p->control_right && p->velocity.x < maxrun) {
        if (p->velocity.x < -slow)
            p->velocity.x += slow;
        p->velocity.x += acc;
        if (p->item_animation == 0)
            p->direction = 1;
    } else if (p->velocity.y == 0.0f) {
        if (p->velocity.x > slow)
            p->velocity.x -= slow;
        else if (p->velocity.x < -slow)
            p->velocity.x += slow;
        else
            p->velocity.x = 0.0f;
    } else {
        if (p->velocity.x > slow * 0.5f)
            p->velocity.x -= slow * 0.5f;
        else if (p->velocity.x < -slow * 0.5f)
            p->velocity.x += slow * 0.5f;
        else
            p->velocity.x = 0.0f;
    }
    /* JumpMovement (jumpHeight is the static default 15). */
    if (p->control_jump) {
        if (p->jump > 0) {
            if (p->velocity.y == 0.0f) {
                p->jump = 0;
            } else {
                p->velocity.y = -jspeed;
                p->jump--;
            }
        } else if (p->velocity.y == 0.0f && p->release_jump) {
            p->velocity.y = -jspeed;
            p->jump = 15;
        }
        p->release_jump = 0;
    } else {
        p->jump = 0;
        p->release_jump = 1;
    }
    /* Gravity. */
    p->velocity.y += grav;
    if (p->velocity.y > maxfall)
        p->velocity.y = maxfall;
    /* DryCollision. */
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    if (p->velocity.y >= grav && !p->control_down)
        rl_step_up(sim, p);
    pos.x = p->position.x;
    pos.y = p->position.y;
    vel.x = p->velocity.x;
    vel.y = p->velocity.y;
    vel = tr_collision_tile_collision(&ctx, pos, vel, p->width, p->height,
                                      p->control_down ? 1 : 0, 0, 1);
    if (ctx.up)
        p->jump = 0;
    sl = tr_collision_slope_collision(&ctx, pos, vel, p->width, p->height, grav, 0);
    p->position.x = sl.x;
    p->position.y = sl.y;
    p->velocity.x = sl.z;
    p->velocity.y = sl.w;
    p->position.x += p->velocity.x;
    p->position.y += p->velocity.y;
    if (p->position.x < 41.0f * 16.0f)
        p->position.x = 41.0f * 16.0f;
    if (p->position.x > (float)(sim->world.max_tiles_x - 42) * 16.0f)
        p->position.x = (float)(sim->world.max_tiles_x - 42) * 16.0f;
    /* --fence N: keep the player within N tiles of the world spawn, the
     * way the world edge clamps it (an RL arena bound, off by default). */
    if (g_fence > 0) {
        float lo = (float)((g_fence_x > 0 ? g_fence_x : sim->world.spawn_tile_x) - g_fence) * 16.0f;
        float hi = (float)((g_fence_x > 0 ? g_fence_x : sim->world.spawn_tile_x) + g_fence) * 16.0f;
        if (p->position.x < lo)
            p->position.x = lo;
        if (p->position.x > hi)
            p->position.x = hi;
    }
}

/* The arena's world edits after load (pin_identity first): --tile-updates
 * 0 is Journey mode's world tile update rate at zero
 * (CreativePowers.ModifyWorldTileUpdateRate): WorldGen.UpdateWorld
 * returns after the liquid update, so no random tile growth. --arena 1
 * keeps play inside ported code: cuttable plants (tall grass, flowers,
 * vines) are cleared once here, as a player mowing would, and critters are
 * despawned right after NPC.SpawnNPC (sim->arena_despawn_critters) and
 * after each tick (te_tick). Sword swings then never reach the
 * unported bait drop (WorldGen.cs 48789) and never hit a critter
 * (Projectile.cs 10385, NPC.cs 45900). Returns the cleared tile count. */
static long te_setup(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck)
{
    long cleared = 0;
    pin_identity(sim, ck);
    if (!g_tile_updates)
        sim->tile_updates_frozen = 1;
    if (g_arena) {
        tr_world_t *w = &ck->world;
        sim->arena_despawn_critters = 1;
        int32_t x;
        int32_t y;
        for (x = 0; x < w->width; x++) {
            for (y = 0; y < w->height; y++) {
                size_t id = tr_tile_id(w, x, y);
                uint16_t t = w->tile_type[id];
                if ((w->state[id].bits & TR_STATE_ACTIVE) && t < 699 && sim->world.tile_cut[t]) {
                    w->state[id].bits &= ~TR_STATE_ACTIVE;
                    w->tile_type[id] = 0;
                    w->state[id].frame_x = 0;
                    w->state[id].frame_y = 0;
                    cleared++;
                }
            }
        }
    }
    /* tick_tape: a full tape with a client identity (0083) starts the
     * client frame after the restore and the pins. */
    if (g_player_full && g_client && tr_client_frame_start(sim) != TR_TICK_OK)
        return -1;
    return cleared;
}

/* --fence N with --player-full 1: the same clamp rl_locomotion applies,
 * after the verified tick (an RL arena bound outside the game). */
static void te_fence(tr_tick_sim_t *sim)
{
    tr_tick_player_t *p = &sim->players[0];
    float lo;
    float hi;
    if (g_fence <= 0)
        return;
    lo = (float)((g_fence_x > 0 ? g_fence_x : sim->world.spawn_tile_x) - g_fence) * 16.0f;
    hi = (float)((g_fence_x > 0 ? g_fence_x : sim->world.spawn_tile_x) + g_fence) * 16.0f;
    if (p->position.x < lo)
        p->position.x = lo;
    if (p->position.x > hi)
        p->position.x = hi;
}

static void make_action(const tr_tick_sim_t *sim, const int32_t *a,
                        tr_tick_action_t *act);

/* One arena tick: the action as a tape line, Main.DoUpdateInWorld, then
 * (outside the verified tick) RL locomotion in --player-full 0 mode, the
 * fence, the critter despawn and the tape's per-tick identity pins.
 * Returns the tick rc. */
static int te_tick(tr_tick_sim_t *sim, const int32_t *a)
{
    tr_tick_action_t act;
    int rc;
    make_action(sim, a, &act);
    /* tick_tape's order: the client frame (a no-op unless started), the
     * tape line, the screen-relative mouse, Main.DoUpdateInWorld. */
    rc = tr_client_frame_before_tick(sim, 0);
    if (rc == TR_TICK_OK)
        rc = tr_tick_apply_action(sim, &act);
    if (rc == TR_TICK_OK) {
        tr_client_frame_after_action(sim, act.mouse_left || act.use,
                                     act.mouse_right || act.interact);
        rc = tr_tick_run_in_world(sim);
    }
    if (rc == TR_TICK_OK) {
        if (!g_player_full) {
            if (g_locomotion)
                rl_locomotion(sim);
        } else {
            te_fence(sim);
        }
        if (g_god)
            sim->players[0].stat_life = sim->players[0].stat_life_max2;
    }
    if (rc == TR_TICK_OK && g_arena) {
        int32_t q;
        for (q = 0; q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++)
            if (sim->npcs[q].active && sim->npcs[q].catch_item > 0)
                sim->npcs[q].active = 0;
    }
    sim->players[0].is_controlled_by_film = 0;
    sim->world.ded_serv = sim->client.on ? 0 : 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    return rc;
}

/* The player is dead: the episode ends (tick_env, parity, real_eval). */
static int te_dead(const tr_tick_sim_t *sim)
{
    return sim->players[0].dead || sim->players[0].stat_life <= 0;
}

/* --king 1: no King Slime (type 50) is active, killed or despawned; the
 * episode ends (tick_env, parity, real_eval). */
/* A part of the --boss: the type itself, or for the Eater of Worlds (13)
 * any head, body or tail segment (a split's body becomes a head a tick
 * after the head dies). */
static int te_boss_part(int32_t type)
{
    return type == g_boss || (g_boss == 13 && type >= 13 && type <= 15);
}

static int te_king_gone(const tr_tick_sim_t *sim)
{
    int32_t i;
    if (!g_king)
        return 0;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++)
        if (sim->npcs[i].active && te_boss_part(sim->npcs[i].type))
            return 0;
    return 1;
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

typedef struct {
    int32_t npc_life[TR_TICK_SIM_NPC_CAP];
    int32_t npc_type[TR_TICK_SIM_NPC_CAP];
    uint8_t npc_live[TR_TICK_SIM_NPC_CAP];
    int32_t life;
} te_track;

static void track_init(const tr_tick_sim_t *sim, te_track *t)
{
    int32_t i;
    memset(t, 0, sizeof(*t));
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        t->npc_live[i] = n->active ? 1u : 0u;
        t->npc_life[i] = n->life;
        t->npc_type[i] = n->type;
    }
    t->life = sim->player_count > 0 ? sim->players[0].stat_life : 0;
}

/* Damage dealt to and kills of non-town NPCs since the last call. */
static void track_step(const tr_tick_sim_t *sim, te_track *t, float *dealt,
                       float *kills, float *hits, float *taken)
{
    int32_t i;
    const tr_tick_player_t *p = &sim->players[0];
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        if (t->npc_live[i] && !n->town_npc && !n->friendly && n->catch_item == 0) {
            if (n->active && n->type == t->npc_type[i] && n->life < t->npc_life[i]) {
                *dealt += (float)(t->npc_life[i] - n->life);
                *hits += 1.0f;
            } else if (!n->active && t->npc_life[i] > 0 && n->life <= 0) {
                /* A kill (despawns keep life > 0 in netMode 0), one-hit kills
                 * from full life included; arena_core.h tg_track_step. */
                *dealt += (float)t->npc_life[i];
                *kills += 1.0f;
                *hits += 1.0f;
            }
        }
        t->npc_live[i] = n->active ? 1u : 0u;
        t->npc_life[i] = n->life;
        t->npc_type[i] = n->type;
    }
    if (p->stat_life < t->life)
        *taken += (float)(t->life - p->stat_life);
    t->life = p->stat_life;
}

static void inv_counts(const tr_tick_player_t *p, float *coins, float *gel,
                       float *dirt, float *stone, float *wood, float *total)
{
    int k;
    *coins = *gel = *dirt = *stone = *wood = *total = 0.0f;
    for (k = 0; k < 59; k++) {
        const tr_tick_item_t *it = &p->inventory[k];
        float s;
        if (it->type <= 0 || it->stack <= 0)
            continue;
        s = (float)it->stack;
        *total += s;
        switch (it->type) {
        case 71: *coins += s; break;
        case 72: *coins += s * 100.0f; break;
        case 73: *coins += s * 10000.0f; break;
        case 74: *coins += s * 1000000.0f; break;
        case 23: *gel += s; break;
        case 2: *dirt += s; break;
        case 3: *stone += s; break;
        case 9: *wood += s; break;
        default: break;
        }
    }
}

static void observe(const tr_tick_sim_t *sim, float *obs, float *info,
                    int dead, int err, int32_t ticks)
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t tx = (int32_t)(cx / 16.0f);
    int32_t ty = (int32_t)(cy / 16.0f);
    float coins, gel, dirt, stone, wood, total;
    int32_t i;
    int32_t j;
    int o = 0;
    int k;
    float best_d[TE_NPCS];
    int32_t best_i[TE_NPCS];
    float nearest_hostile = 1e9f;
    float nh_dx = 0.0f;
    float nh_dy = 0.0f;
    int32_t hostile = 0;

    obs[o++] = clampf(p->velocity.x / 8.0f, -2.0f, 2.0f);
    obs[o++] = clampf(p->velocity.y / 8.0f, -2.0f, 2.0f);
    obs[o++] = p->stat_life_max2 > 0 ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
    obs[o++] = (float)p->direction;
    obs[o++] = p->velocity.y == 0.0f ? 1.0f : 0.0f;
    obs[o++] = p->item_animation > 0 ? 1.0f : 0.0f;
    /* Swing readiness and reach: releaseUseItem (a press starts a swing),
     * swing progress, and the nearest monster's distance (filled below). */
    obs[o++] = p->release_use_item ? 1.0f : 0.0f;
    obs[o++] = clampf((float)p->item_animation / 30.0f, 0.0f, 1.0f);
    {
        int reach_slot = o;
        obs[o++] = 0.0f; /* monster within 2.5 tiles */
        obs[o++] = 1.0f; /* nearest monster distance / 50 tiles, 1 if none */
        obs[o++] = p->selected_item == 0 ? 1.0f : 0.0f;
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            float dx;
            float dy;
            float d;
            if (!is_monster(n))
                continue;
            dx = n->position.x + (float)n->width * 0.5f - cx;
            dy = n->position.y + (float)n->height * 0.5f - cy;
            d = sqrtf(dx * dx + dy * dy) / 16.0f;
            if (d < 2.5f)
                obs[reach_slot] = 1.0f;
            if (d / 50.0f < obs[reach_slot + 1])
                obs[reach_slot + 1] = d / 50.0f;
        }
    }

    for (j = 0; j < TE_GRID_H; j++) {
        for (i = 0; i < TE_GRID_W; i++) {
            int32_t x = tx - TE_GRID_W / 2 + i;
            int32_t y = ty - TE_GRID_H / 2 + j;
            float v = 0.0f;
            if (x < 0 || y < 0 || x >= w->width || y >= w->height) {
                v = 1.0f;
            } else {
                size_t id = tr_tile_id(w, x, y);
                if (w->state[id].bits & TR_STATE_ACTIVE) {
                    uint16_t t = w->tile_type[id];
                    if (t < 699 && sim->world.tile_solid[t])
                        v = sim->world.tile_solid_top[t] ? 0.5f : 1.0f;
                    else
                        v = 0.1f;
                } else if (w->liquid && w->liquid[id].amount > 0) {
                    v = -0.5f;
                }
            }
            obs[o++] = v;
        }
    }

    for (k = 0; k < TE_NPCS; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float dx;
        float dy;
        float d;
        if (!n->active)
            continue;
        dx = n->position.x + (float)n->width * 0.5f - cx;
        dy = n->position.y + (float)n->height * 0.5f - cy;
        d = sqrtf(dx * dx + dy * dy);
        if (is_monster(n)) {
            hostile++;
            if (d < nearest_hostile) {
                nearest_hostile = d;
                nh_dx = dx;
                nh_dy = dy;
            }
        }
        for (k = 0; k < TE_NPCS; k++) {
            if (d < best_d[k]) {
                int m;
                for (m = TE_NPCS - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TE_NPCS; k++) {
        if (best_i[k] >= 0 && best_d[k] < 800.0f) {
            const tr_tick_npc_t *n = &sim->npcs[best_i[k]];
            obs[o++] = (n->position.x + (float)n->width * 0.5f - cx) / 800.0f;
            obs[o++] = (n->position.y + (float)n->height * 0.5f - cy) / 800.0f;
            obs[o++] = n->life_max > 0 ? (float)n->life / (float)n->life_max : 0.0f;
            obs[o++] = is_monster(n) ? 1.0f : 0.0f;
            obs[o++] = 1.0f;
        } else {
            for (i = 0; i < 5; i++)
                obs[o++] = 0.0f;
        }
    }

    for (k = 0; k < TE_ITEMS; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        float dx;
        float dy;
        float d;
        if (!it->active)
            continue;
        dx = it->position.x - cx;
        dy = it->position.y - cy;
        d = sqrtf(dx * dx + dy * dy);
        for (k = 0; k < TE_ITEMS; k++) {
            if (d < best_d[k]) {
                int m;
                for (m = TE_ITEMS - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TE_ITEMS; k++) {
        if (best_i[k] >= 0 && best_d[k] < 800.0f) {
            const tr_tick_item_t *it = &sim->items[best_i[k]];
            obs[o++] = (it->position.x - cx) / 800.0f;
            obs[o++] = (it->position.y - cy) / 800.0f;
            obs[o++] = 1.0f;
        } else {
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
        }
    }

    obs[o++] = sim->world.day_time ? 1.0f : 0.0f;
    obs[o++] = (float)sin(sim->world.time / 54000.0 * 3.14159265);
    obs[o++] = (float)cos(sim->world.time / 54000.0 * 3.14159265);

    inv_counts(p, &coins, &gel, &dirt, &stone, &wood, &total);
    /* Inventory counts squashed by x / (x + k): division rounds the same
     * on the CPU and the GPU, log1pf does not (glibc and CUDA differ by an
     * ulp on some values, which broke GPU-to-host observation parity once
     * coins drop). */
    obs[o++] = gel / (gel + 20.0f);
    obs[o++] = dirt / (dirt + 50.0f);
    obs[o++] = stone / (stone + 50.0f);
    obs[o++] = wood / (wood + 50.0f);
    obs[o++] = coins / (coins + 1000.0f);
    /* Nearest monster at any distance: the NPC slots above stop at 800 px
     * and slimes spawn off screen, farther than that. */
    obs[o++] = nearest_hostile < 1e8f ? clampf(nh_dx / 1600.0f, -4.0f, 4.0f) : 0.0f;
    obs[o++] = nearest_hostile < 1e8f ? clampf(nh_dy / 1600.0f, -4.0f, 4.0f) : 0.0f;
    obs[o++] = nearest_hostile < 1e8f ? 1.0f : 0.0f;

    info[0] = cx / 16.0f;
    info[1] = cy / 16.0f;
    info[2] = p->velocity.x;
    info[3] = p->velocity.y;
    info[4] = (float)p->stat_life;
    info[5] = (float)p->stat_life_max2;
    info[6] = dead ? 1.0f : 0.0f;
    /* 7..9 and 21 (dealt, kills, taken, hits) are filled by the caller. */
    info[10] = coins;
    info[11] = gel;
    info[12] = dirt;
    info[13] = stone;
    info[14] = wood;
    info[15] = total;
    info[16] = (float)hostile;
    info[17] = nearest_hostile < 1e8f ? nearest_hostile / 16.0f : -1.0f;
    info[18] = err ? 1.0f : 0.0f;
    info[19] = (float)ticks;
    info[20] = (float)sim->world.time;
    info[22] = sim->world.day_time ? 1.0f : 0.0f;
    info[23] = (float)p->selected_item;
}

static void make_action(const tr_tick_sim_t *sim, const int32_t *a,
                        tr_tick_action_t *act)
{
    static const float dirs[8][2] = {
        {1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f},
        {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f}
    };
    const tr_tick_player_t *p = &sim->players[0];
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t aim = a[3];
    float tx = 0.0f;
    float ty = 0.0f;
    tr_tick_action_idle(act);
    if (aim == 8) {
        /* Aim at the nearest monster, or straight ahead if none. */
        float best = 1e18f;
        int32_t i;
        tx = (float)p->direction * 48.0f;
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            float dx;
            float dy;
            if (!is_monster(n))
                continue;
            dx = n->position.x + (float)n->width * 0.5f - cx;
            dy = n->position.y + (float)n->height * 0.5f - cy;
            if (dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                tx = dx;
                ty = dy;
            }
        }
    } else {
        aim &= 7;
        tx = dirs[aim][0] * 48.0f;
        ty = dirs[aim][1] * 48.0f;
    }
    act->left = a[0] == 1;
    act->right = a[0] == 2;
    act->jump = a[1] ? 1u : 0u;
    act->use = a[2] ? 1u : 0u;
    act->mouse_x = (int32_t)(cx + tx);
    act->mouse_y = (int32_t)(cy + ty);
    act->selected_item = a[4] >= 0 && a[4] < 5 ? a[4] : 0;
}

/* One episode in a forked child. It reports its first observation for the
 * generation in env_gen, then steps once per group generation. Returns
 * when a step finds the episode over (the holder forks the next child,
 * which reports for that same generation). */
static void episode(tr_tick_sim_t *sim, int idx, int32_t frame_skip, int32_t max_steps)
{
    te_track tr;
    int32_t seed = *env_seed(idx);
    int32_t steps = 0;
    int32_t ticks = 0;
    uint32_t seen = *env_gen(idx);

    if (seed != 0)
        tr_rng_stream_seed(&sim->main_rand, seed);
    sim->main_rand.verify = 0;
    sim->main_rand.calls = NULL;
    track_init(sim, &tr);
    observe(sim, env_obs(idx), env_info(idx), 0, 0, 0);
    env_info(idx)[7] = env_info(idx)[8] = env_info(idx)[9] = env_info(idx)[21] = 0.0f;
    *env_done(idx) = 0;
    *env_err(idx) = 0;
    *env_steps(idx) = 0;
    te_complete(idx);
    for (;;) {
        float dealt = 0.0f;
        float kills = 0.0f;
        float taken = 0.0f;
        float hits = 0.0f;
        int dead = 0;
        int won = 0;
        int err = 0;
        int32_t k;
        seen = te_wait_step(idx, seen);
        *env_gen(idx) = seen;
        if (*env_done(idx)) {
            /* Hand the step to the parked child of the next episode. */
            __atomic_add_fetch(env_turn(idx), 1, __ATOMIC_RELEASE);
            futex_wake(env_turn(idx), 1);
            return;
        }
        for (k = 0; k < frame_skip; k++) {
            int rc = te_tick(sim, env_action(idx));
            ticks++;
            if (rc != TR_TICK_OK) {
                err = rc == TR_TICK_ERR_UNIMPLEMENTED ? 1 : 2;
                break;
            }
            track_step(sim, &tr, &dealt, &kills, &hits, &taken);
            if (te_dead(sim)) {
                dead = 1;
                break;
            }
            if (te_king_gone(sim)) {
                won = 1;
                break;
            }
        }
        steps++;
        observe(sim, env_obs(idx), env_info(idx), dead, err, ticks);
        if (idx == 0 && g_frames[0])
            write_frame(sim, g_frames, steps);
        env_info(idx)[7] = dealt;
        env_info(idx)[8] = kills;
        env_info(idx)[9] = taken;
        env_info(idx)[21] = hits;
        *env_err(idx) = err;
        *env_steps(idx) = steps;
        if (err || dead || won || steps >= max_steps) {
            *env_done(idx) = 1;
            if (err)
                fprintf(stderr, "env %d %s\n", idx, sim->err);
        }
        te_complete(idx);
    }
}

/* Fork episode child `turn` of env idx: it waits until env_turn reaches
 * its turn, then plays one episode. Returns the pid (-1 on failure). */
static pid_t te_fork_episode(tr_tick_sim_t *sim, int idx, uint32_t turn, const te_cfg *cfg)
{
    pid_t c = fork();
    if (c != 0)
        return c;
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    {
        uint32_t v;
        while ((v = __atomic_load_n(env_turn(idx), __ATOMIC_ACQUIRE)) != turn)
            futex_wait(env_turn(idx), v);
    }
    episode(sim, idx, cfg->frame_skip, cfg->max_steps);
    _exit(3);
}

/* TE_NO_MAIN: tests/tick_mt_bench.c includes this file for the env's exact
 * setup, tick, action and observation code and supplies its own main. */
#ifndef TE_NO_MAIN
int main(int argc, char **argv)
{
    te_cfg cfg;
    void *mem;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim;
    char err[512];
    int fd;
    size_t sz;
    size_t off;
    int i;
    int rc;

    rc = parse_args(&cfg, argc, argv);
    if (rc)
        return rc;
    mem = malloc(TE_ARENA);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!mem || !sim)
        return 1;
    tr_ck_arena_init(&arena, mem, TE_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(cfg.input, &arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "load failed rc=%d %s\n", rc, err);
        return 1;
    }
    rc = tr_tick_sim_load(sim, &ck);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim load failed %s\n", sim->err);
        return 1;
    }
    if (sim->player_count < 1 || !sim->players[0].active) {
        fprintf(stderr, "no local player\n");
        return 1;
    }
    {
        long cleared = te_setup(sim, &ck);
        if (cleared < 0) {
            fprintf(stderr, "setup failed %s\n", sim->err);
            return 1;
        }
        if (g_arena)
            fprintf(stderr, "arena: cleared %ld cuttable tiles\n", cleared);
    }

    off = TE_HEADER;
    sz = off;
    sz += (size_t)cfg.envs * TE_ACT * 4;
    sz += (size_t)cfg.envs * 4;
    sz += (size_t)cfg.envs * TE_OBS * 4;
    sz += (size_t)cfg.envs * TE_INFO * 4;
    sz += (size_t)cfg.envs * 4 * 5;
    sz += (size_t)cfg.groups * TE_SYNC;
    fd = open(cfg.shm, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0 || ftruncate(fd, (off_t)sz) != 0) {
        fprintf(stderr, "shm %s: %s\n", cfg.shm, strerror(errno));
        return 1;
    }
    g_base = (uint8_t *)mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (g_base == MAP_FAILED)
        return 1;
    memset(g_base, 0, sz);
    g_hdr = (te_header *)g_base;
    g_hdr->version = TE_VERSION;
    g_hdr->n_envs = cfg.envs;
    g_hdr->obs_dim = TE_OBS;
    g_hdr->info_dim = TE_INFO;
    g_hdr->act_dim = TE_ACT;
    g_hdr->frame_skip = cfg.frame_skip;
    g_hdr->max_steps = cfg.max_steps;
    g_hdr->off_actions = (int64_t)off; off += (size_t)cfg.envs * TE_ACT * 4;
    g_hdr->off_seeds = (int64_t)off; off += (size_t)cfg.envs * 4;
    g_hdr->off_obs = (int64_t)off; off += (size_t)cfg.envs * TE_OBS * 4;
    g_hdr->off_info = (int64_t)off; off += (size_t)cfg.envs * TE_INFO * 4;
    g_hdr->off_done = (int64_t)off; off += (size_t)cfg.envs * 4;
    g_hdr->off_err = (int64_t)off; off += (size_t)cfg.envs * 4;
    g_hdr->off_steps = (int64_t)off; off += (size_t)cfg.envs * 4;
    g_hdr->off_env_gen = (int64_t)off; off += (size_t)cfg.envs * 4;
    g_hdr->off_env_turn = (int64_t)off; off += (size_t)cfg.envs * 4;
    g_hdr->off_sync = (int64_t)off;
    g_hdr->n_groups = cfg.groups;
    /* Generation 1 is every env's first observation. */
    for (i = 0; i < cfg.envs; i++)
        *env_gen(i) = 1;
    for (i = 0; i < cfg.groups; i++) {
        group_sync(i)->gen = 1;
        group_sync(i)->pending = 0;
        group_sync(i)->fin = 0;
    }
    for (i = 0; i < cfg.envs; i++)
        group_sync(env_group(i))->pending++;

    __atomic_store_n(&g_hdr->magic, TE_MAGIC, __ATOMIC_RELEASE);
    printf("READY envs=%d obs=%d info=%d act=%d groups=%d\n", cfg.envs, TE_OBS, TE_INFO,
           TE_ACT, cfg.groups);
    fflush(stdout);

    for (i = 0; i < cfg.envs; i++) {
        pid_t pid = fork();
        if (pid < 0)
            return 1;
        if (pid == 0) {
            prctl(PR_SET_PDEATHSIG, SIGTERM);
            /* Holder: keep the pristine state, fork one child per
             * episode, the next one ahead of time. Child t runs once
             * env_turn reaches t. */
            uint32_t t = 0;
            pid_t cur = te_fork_episode(sim, i, t, &cfg);
            for (;;) {
                int st;
                pid_t nxt = te_fork_episode(sim, i, t + 1, &cfg);
                if (cur < 0 || nxt < 0)
                    _exit(1);
                if (waitpid(cur, &st, 0) < 0)
                    _exit(1);
                if (!WIFEXITED(st) || WEXITSTATUS(st) != 3) {
                    kill(nxt, SIGTERM);
                    _exit(0);
                }
                cur = nxt;
                t++;
            }
        }
    }
    while (wait(NULL) > 0)
        ;
    return 0;
}
#endif
