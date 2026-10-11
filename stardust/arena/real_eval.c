/* real_eval: run a PufferLib-trained policy (or uniform random actions) on
 * the real CPU tick with tick_env's RL settings, and report per-episode
 * kills, hits, damage, gel and unported errors.
 *
 *   real_eval --weights PATH [--hidden H --layers L] [--ini PATH]
 *             [--episodes N] [--workers K] [--steps S] [--seed0 S]
 *             [--greedy 0|1] [--random 0|1] [--frames DIR] [--json OUT]
 *             [--precision bf16|fp32] [--align 8|4] [--input CHECKPOINT]
 *             [--dump-obs PATH] [--dump-logits PATH] [--px 0|1] [--tape PATH]
 *             [--statelog DIR]
 *
 * --px 1 feeds a pixel-observation policy (the -DTG_PX_OBS trainer build):
 * tick_env's 11 head scalars, the 64x36x7 pixel observation of
 * stardust/arena/arena_obs_px.h computed on the real tick's light map and
 * entities (tile and wall ids divided by 700 and 350 as the trainer
 * does), and the tail's last 11 scalars.
 *
 * The world checkpoint (TE_DEFAULT_SCENARIO unless --input) is loaded once
 * with tick_env's identity and the RL options --tile-updates 0 --arena 1
 * and tick_env's default --player-full 1 (--player-full 0: the old e0
 * abort tick plus --locomotion 1). K worker processes
 * (at most 32) each run episodes e = w, w + K, ...: every episode is a fork
 * of the pristine state, main_rand seeded with seed0 + e like tick_env, then
 * up to S steps of observe -> policy -> make_action (item 0) -> frame_skip
 * 4 ticks. An episode ends on S steps, player death, or a failed tick
 * (unported site; the error text is kept).
 *
 * The policy is PufferLib's default net (see eval_net.h): hidden and layers
 * come from --hidden/--layers, else --ini [policy], else are inferred from
 * the checkpoint size. The MinGRU state is zero at episode start. Default
 * precision bf16 emulates the default (bf16) trainer's rollout forward;
 * fp32 is src/puffercpu.c's forward. --dump-obs writes episode 0's
 * observations (float32, TE_OBS per step) for forward checks.
 */
#define main te_main
#include "../../hellstone/tests/tick_env.c"
#undef main

#include <sys/time.h>
#include <time.h>

#include "terraria/light.h"
#include "terraria/numeric.h"
#include "eval_net.h"

enum { RE_HEADS = 4, RE_MAX_WORKERS = 32 };
static const int k_act_sizes[RE_HEADS] = {3, 2, 2, 9};

typedef struct {
    int32_t finished;
    int32_t steps;
    int32_t ticks;
    int32_t dead;
    int32_t won; /* --king 1: King Slime killed (te_king_gone) */
    int32_t err;
    float king_frac; /* --king 1: King Slime's life / lifeMax at the end */
    /* --king 1 diagnostics: ticks with King Slime's center within 10 tiles
     * of the player's; life lost on ticks the player's hitbox touches King
     * Slime's (contact) and on the other ticks; touching hits. */
    int32_t king_near;
    float taken_king, taken_other;
    int32_t king_touch_hits;
    int32_t wf_max; /* --waterfall 1: most waterfalls FindWaterfalls held */
    float kills;
    float kills_other; /* kills of types other than the boss and its servants (5) */
    int32_t seen[24]; /* NPC types other than the boss seen active (first 24) */
    int32_t nseen;
    float hits;
    float dealt;
    float taken;
    float gel;
    double secs;
    char site[240];
} re_result;

typedef struct {
    char weights[4096];
    char ini[4096];
    char input[4096];
    char frames[4096];
    char json[4096];
    char dump_obs[4096];
    char dump_logits[4096];
    char statelog[4096];
    char tape[4096];
    int hidden;
    int layers;
    int episodes;
    int workers;
    int steps;
    int seed0;
    int greedy;
    int px;
    int random;
    int precision;
    int align;
} re_cfg;

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int usage(void)
{
    fprintf(stderr,
            "usage: real_eval (--weights PATH | --random 1) [--hidden H --layers L] "
            "[--ini PATH] [--episodes N] [--workers K<=32] [--steps S] [--seed0 S] "
            "[--greedy 0|1] [--frames DIR] [--fence N] [--battle 0|1] [--player-full 0|1] [--client 0|1] [--json OUT] [--precision bf16|fp32] "
            "[--align 8|4] [--input CHECKPOINT] [--dump-obs PATH]\n");
    return 2;
}

static int parse(re_cfg *c, int argc, char **argv)
{
    int i;
    memset(c, 0, sizeof(*c));
    snprintf(c->input, sizeof(c->input), "%s",
             TE_DEFAULT_SCENARIO);
    c->episodes = 64;
    c->workers = 16;
    c->steps = 1000;
    c->seed0 = 1;
    c->precision = EN_BF16;
    c->align = 8;
    for (i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i];
        const char *v = argv[i + 1];
        if (!strcmp(k, "--weights")) snprintf(c->weights, sizeof(c->weights), "%s", v);
        else if (!strcmp(k, "--ini")) snprintf(c->ini, sizeof(c->ini), "%s", v);
        else if (!strcmp(k, "--input")) snprintf(c->input, sizeof(c->input), "%s", v);
        else if (!strcmp(k, "--frames")) snprintf(c->frames, sizeof(c->frames), "%s", v);
        else if (!strcmp(k, "--fence")) g_fence = atoi(v);
        else if (!strcmp(k, "--fence-x")) g_fence_x = atoi(v);
        else if (!strcmp(k, "--liquid")) g_liquid = atoi(v);
        else if (!strcmp(k, "--battle")) g_battle = atoi(v);
        else if (!strcmp(k, "--king")) g_king = atoi(v);
        else if (!strcmp(k, "--boss")) { g_boss = atoi(v); g_king = g_boss > 0; }
        else if (!strcmp(k, "--king-life")) g_king_life = atoi(v);
        else if (!strcmp(k, "--waterfall")) g_waterfall = atoi(v);
        else if (!strcmp(k, "--spawns")) g_spawns = atoi(v);
        else if (!strcmp(k, "--player-full")) g_player_full = atoi(v);
        else if (!strcmp(k, "--client")) g_client = atoi(v);
        else if (!strcmp(k, "--json")) snprintf(c->json, sizeof(c->json), "%s", v);
        else if (!strcmp(k, "--dump-obs")) snprintf(c->dump_obs, sizeof(c->dump_obs), "%s", v);
        else if (!strcmp(k, "--px")) c->px = atoi(v);
        else if (!strcmp(k, "--dump-logits")) snprintf(c->dump_logits, sizeof(c->dump_logits), "%s", v);
        else if (!strcmp(k, "--statelog")) snprintf(c->statelog, sizeof(c->statelog), "%s", v);
        else if (!strcmp(k, "--tape")) snprintf(c->tape, sizeof(c->tape), "%s", v);
        else if (!strcmp(k, "--hidden")) c->hidden = atoi(v);
        else if (!strcmp(k, "--layers")) c->layers = atoi(v);
        else if (!strcmp(k, "--episodes")) c->episodes = atoi(v);
        else if (!strcmp(k, "--workers")) c->workers = atoi(v);
        else if (!strcmp(k, "--steps")) c->steps = atoi(v);
        else if (!strcmp(k, "--seed0")) c->seed0 = atoi(v);
        else if (!strcmp(k, "--greedy")) c->greedy = atoi(v);
        else if (!strcmp(k, "--random")) c->random = atoi(v);
        else if (!strcmp(k, "--align")) c->align = atoi(v);
        else if (!strcmp(k, "--precision")) {
            if (!strcmp(v, "bf16")) c->precision = EN_BF16;
            else if (!strcmp(v, "fp32")) c->precision = EN_FP32;
            else return usage();
        } else {
            fprintf(stderr, "unknown argument %s\n", k);
            return usage();
        }
    }
    if (i != argc || (!c->random && !c->weights[0]) || c->episodes < 1 || c->workers < 1
        || c->steps < 1 || (c->align != 4 && c->align != 8))
        return usage();
    if (c->workers > RE_MAX_WORKERS) {
        fprintf(stderr, "workers capped at %d\n", RE_MAX_WORKERS);
        c->workers = RE_MAX_WORKERS;
    }
    if (c->workers > c->episodes)
        c->workers = c->episodes;
    return 0;
}

/* [policy] hidden_size / num_layers from a PufferLib ini (only fills
 * values not given on the command line). */
static void read_ini(re_cfg *c)
{
    FILE *f = fopen(c->ini, "r");
    char line[1024];
    int in_policy = 0;
    if (!f) {
        fprintf(stderr, "cannot read ini %s\n", c->ini);
        return;
    }
    while (fgets(line, sizeof(line), f)) {
        char key[256];
        char val[256];
        char *p = line;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '[') {
            in_policy = !strncmp(p, "[policy]", 8);
            continue;
        }
        if (!in_policy || sscanf(p, "%255[^ =\t] = %255s", key, val) != 2)
            continue;
        if (!strcmp(key, "hidden_size") && c->hidden <= 0)
            c->hidden = atoi(val);
        else if (!strcmp(key, "num_layers") && c->layers <= 0)
            c->layers = atoi(val);
    }
    fclose(f);
}

/* tick_env main's load: checkpoint, sim, identity, RL options. */
static tr_ck_arena_t g_re_arena;
static tr_tick_checkpoint_t *g_re_ck;

/* --statelog DIR (episode 0): tick_tape's per-tick state log of the episode,
 * for a field diff against the client's (cs/client-mod/firstdiv.py). */
static int re_slog_tick(tr_tick_statelog_t *log, tr_tick_sim_t *sim, int32_t tick)
{
    char err[512];
    int rc = tr_tick_sim_store(sim, g_re_ck);
    if (rc != TR_TICK_OK)
        return -1;
    err[0] = 0;
    if (tr_tick_statelog_prepare(log, g_re_ck, &g_re_arena, err, sizeof(err)) != TR_CK_OK) {
        fprintf(stderr, "statelog prepare: %s\n", err);
        return -1;
    }
    return tr_tick_statelog_capture(log, g_re_ck, tick, (int64_t)sim->main_rand.draw_count,
                                    tr_rng_state_digest(&sim->main_rand), err, sizeof(err));
}

static tr_tick_sim_t *load_world(const char *input, tr_tick_checkpoint_t *ck)
{
#define arena g_re_arena
    g_re_ck = ck;
    void *mem = malloc(TE_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    char err[512];
    int rc;
    if (!mem || !sim)
        return NULL;
    tr_ck_arena_init(&arena, mem, TE_ARENA);
    tr_tick_checkpoint_init(ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(input, &arena, ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "load failed rc=%d %s\n", rc, err);
        return NULL;
    }
    rc = tr_tick_sim_load(sim, ck);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim load failed %s\n", sim->err);
        return NULL;
    }
#undef arena
    if (sim->player_count < 1 || !sim->players[0].active) {
        fprintf(stderr, "no local player\n");
        return NULL;
    }
    g_locomotion = 1;
    g_tile_updates = 0;
    g_arena = 1;
    if (te_setup(sim, ck) < 0) {
        fprintf(stderr, "setup failed %s\n", sim->err);
        return NULL;
    }
    return sim;
}

/* The pixel observation (arena_obs_px.h, same cell function as parity.c
 * real_obs_px) on the real tick. */
enum { RE_PX_W = 64, RE_PX_H = 36, RE_PX_C = 7, RE_PX_N = RE_PX_W * RE_PX_H * RE_PX_C,
       RE_PX_OBS = 11 + RE_PX_N + 11 };

static int re_px_covers(float px, float py, int32_t w, int32_t h, int32_t x, int32_t y)
{
    float tx = (float)(x * 16), ty = (float)(y * 16);
    return px < tx + 16.0f && px + (float)w > tx && py < ty + 16.0f && py + (float)h > ty;
}

static void re_obs_px(const tr_tick_sim_t *sim, const float *vec, float *o)
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int32_t cx = tr_f32_to_i32((p->position.x + (float)p->width * 0.5f) / 16.0f);
    int32_t cy = tr_f32_to_i32((p->position.y + (float)p->height * 0.5f) / 16.0f);
    int32_t i, j, k;
    for (k = 0; k < 11; k++)
        o[k] = vec[k];
    for (k = 0; k < 11; k++)
        o[11 + RE_PX_N + k] = vec[TE_OBS - 11 + k];
    for (j = 0; j < RE_PX_H; j++) {
        for (i = 0; i < RE_PX_W; i++) {
            float *c = o + 11 + ((size_t)j * RE_PX_W + (size_t)i) * RE_PX_C;
            int32_t x = cx - RE_PX_W / 2 + i, y = cy - RE_PX_H / 2 + j;
            tr_light_vec3_t lc = tr_light_get_color(sim, x, y);
            float lum = (lc.x + lc.y + lc.z) / 3.0f, tile = 0.0f, wall = 0.0f;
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
                    && re_px_covers(n->position.x, n->position.y, n->width, n->height, x, y)) {
                    float f = (float)n->life / (float)n->life_max;
                    if (f > npc)
                        npc = f;
                }
            }
            for (k = 0; k < sim->projectile_count; k++) {
                const tr_tick_projectile_t *q = &sim->projectiles[k];
                if (q->active && re_px_covers(q->position.x, q->position.y, q->width, q->height, x, y)) {
                    if (q->friendly)
                        fproj = 1.0f;
                    if (q->hostile)
                        hproj = 1.0f;
                }
            }
            if (re_px_covers(p->position.x, p->position.y, p->width, p->height, x, y))
                plr = 1.0f;
            c[0] = 0.44f * lum;
            c[1] = tile * (1.0f / 700.0f);
            c[2] = wall * (1.0f / 350.0f);
            c[3] = npc;
            c[4] = fproj;
            c[5] = hproj;
            c[6] = plr;
        }
    }
}

/* One episode in a forked child; mirrors tick_env episode(). */
static void run_episode(tr_tick_sim_t *sim, const re_cfg *c, const en_net *net, int e,
                        re_result *r)
{
    float obs[TE_OBS];
    static float pxo[RE_PX_OBS];
    float info[TE_INFO];
    te_track tr;
    en_ctx ctx;
    int32_t a[TE_ACT];
    int32_t seed = c->seed0 + e;
    uint64_t rng = ((uint64_t)(uint32_t)seed + 1u) * 0x9E3779B97F4A7C15ULL ^ 0xD1B54A32D192ED03ULL;
    float gel_prev;
    double t0 = now_s();
    int frames = e == 0 && c->frames[0];
    FILE *dump = e == 0 && c->dump_obs[0] ? fopen(c->dump_obs, "wb") : NULL;
    FILE *dlog = e == 0 && c->dump_logits[0] ? fopen(c->dump_logits, "wb") : NULL;
    tr_tick_statelog_t *slog = NULL;
    FILE *tape = e == 0 && c->tape[0] ? fopen(c->tape, "w") : NULL;
    if (e == 0 && c->statelog[0]) {
        char serr[512];
        slog = tr_tick_statelog_open(c->statelog, g_re_ck, serr, sizeof(serr));
        if (!slog)
            fprintf(stderr, "statelog open: %s\n", serr);
    }

    if (!rng)
        rng = 1;
    if (seed != 0)
        tr_rng_stream_seed(&sim->main_rand, seed);
    sim->main_rand.verify = 0;
    sim->main_rand.calls = NULL;
    if (!c->random) {
        if (en_ctx_init(net, &ctx))
            _exit(1);
        en_reset(net, &ctx);
    }
    track_init(sim, &tr);
    if (slog && re_slog_tick(slog, sim, 0) != 0)
        slog = NULL;
    observe(sim, obs, info, 0, 0, 0);
    gel_prev = info[11];
    if (frames)
        write_frame(sim, c->frames, 0);
    while (r->steps < c->steps) {
        int k;
        int err = 0;
        int dead = 0;
        memset(a, 0, sizeof(a));
        if (dump && !c->px)
            fwrite(obs, sizeof(float), TE_OBS, dump);
        if (c->random) {
            for (k = 0; k < RE_HEADS; k++)
                a[k] = (int32_t)(en_rng_next(&rng) % (uint64_t)k_act_sizes[k]);
        } else {
            if (c->px) {
                re_obs_px(sim, obs, pxo);
                if (dump)
                    fwrite(pxo, sizeof(float), RE_PX_OBS, dump);
            }
            en_forward(net, &ctx, c->px ? pxo : obs);
            if (dlog)
                fwrite(ctx.out, sizeof(float), (size_t)net->atn_sum + 1, dlog);
            en_act(net, ctx.out, c->greedy, &rng, a);
        }
        a[4] = 0; /* item fixed to hotbar slot 0 */
        for (k = 0; k < 4; k++) {
            int rc;
            if (tape) {
                /* The tick's tape line (oracle tape format, LuminiteTickTape
                 * ParseActionLine): tick, keys, mouse x, y, mouse buttons,
                 * selected item. */
                tr_tick_action_t ta;
                char keys[64] = "";
                make_action(sim, a, &ta);
                if (ta.left) strcat(keys, keys[0] ? "+left" : "left");
                if (ta.right) strcat(keys, keys[0] ? "+right" : "right");
                if (ta.jump) strcat(keys, keys[0] ? "+jump" : "jump");
                if (ta.use) strcat(keys, keys[0] ? "+use" : "use");
                fprintf(tape, "%d, %s, %d, %d, 0, 0, %d\n", (int)r->ticks, keys, (int)ta.mouse_x,
                        (int)ta.mouse_y, (int)ta.selected_item);
            }
            rc = te_tick(sim, a);
            r->ticks++;
            if (sim->waterfall.count > r->wf_max)
                r->wf_max = sim->waterfall.count;
            if (slog && re_slog_tick(slog, sim, r->ticks) != 0)
                slog = NULL;
            if (rc != TR_TICK_OK) {
                err = rc == TR_TICK_ERR_UNIMPLEMENTED ? 1 : 2;
                break;
            }
            {
                float before = r->taken;
                {
                    int32_t q;
                    for (q = 0; q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++) {
                        const tr_tick_npc_t *kn = &sim->npcs[q];
                        if (tr.npc_live[q] && !kn->active && tr.npc_life[q] > 0
                            && kn->life <= 0
                            && !te_boss_part(tr.npc_type[q]) && tr.npc_type[q] != 5)
                            r->kills_other += 1.0f;
                        if (kn->active && !te_boss_part(kn->type)) {
                            int32_t z;
                            for (z = 0; z < r->nseen && r->seen[z] != kn->type; z++)
                                ;
                            if (z == r->nseen && r->nseen < 24)
                                r->seen[r->nseen++] = kn->type;
                        }
                    }
                }
                track_step(sim, &tr, &r->dealt, &r->kills, &r->hits, &r->taken);
                if (g_king) {
                    const tr_tick_player_t *pp = &sim->players[0];
                    float pcx = pp->position.x + (float)pp->width * 0.5f;
                    float pcy = pp->position.y + (float)pp->height * 0.5f;
                    int touch = 0;
                    int32_t q;
                    for (q = 0; q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++) {
                        const tr_tick_npc_t *kn = &sim->npcs[q];
                        float dx, dy;
                        if (!kn->active || !te_boss_part(kn->type))
                            continue;
                        dx = kn->position.x + (float)kn->width * 0.5f - pcx;
                        dy = kn->position.y + (float)kn->height * 0.5f - pcy;
                        if (dx * dx + dy * dy < 160.0f * 160.0f)
                            r->king_near++;
                        if (pp->position.x < kn->position.x + (float)kn->width
                            && kn->position.x < pp->position.x + (float)pp->width
                            && pp->position.y < kn->position.y + (float)kn->height
                            && kn->position.y < pp->position.y + (float)pp->height)
                            touch = 1;
                    }
                    if (r->taken > before) {
                        if (touch) {
                            r->taken_king += r->taken - before;
                            r->king_touch_hits++;
                        } else {
                            r->taken_other += r->taken - before;
                        }
                    }
                }
            }
            if (te_dead(sim)) {
                dead = 1;
                break;
            }
            if (te_king_gone(sim)) {
                r->won = 1;
                break;
            }
        }
        r->steps++;
        observe(sim, obs, info, dead, err, r->ticks);
        if (info[11] > gel_prev)
            r->gel += info[11] - gel_prev;
        gel_prev = info[11];
        if (frames)
            write_frame(sim, c->frames, r->steps);
        if (err) {
            r->err = err;
            snprintf(r->site, sizeof(r->site), "%s", sim->err);
            break;
        }
        if (dead) {
            r->dead = 1;
            break;
        }
        if (r->won)
            break;
    }
    if (g_king) {
        int32_t q;
        r->king_frac = 0.0f;
        for (q = 0; q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++)
            if (sim->npcs[q].active && te_boss_part(sim->npcs[q].type) && sim->npcs[q].life_max > 0)
                r->king_frac = (float)sim->npcs[q].life / (float)sim->npcs[q].life_max;
        /* Despawned without dying is not a win. */
        if (r->won) {
            int32_t killed = 0;
            for (q = 0; q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++)
                if (te_boss_part(sim->npcs[q].type) && sim->npcs[q].life <= 0)
                    killed = 1;
            if (!killed)
                r->won = 0;
        }
    }
    if (dump)
        fclose(dump);
    if (dlog)
        fclose(dlog);
    if (tape)
        fclose(tape);
    if (slog)
        (void)tr_tick_statelog_close(slog, g_re_ck, "{}");
    r->secs = now_s() - t0;
    __atomic_store_n(&r->finished, 1, __ATOMIC_RELEASE);
}

static void json_str(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\')
            fprintf(f, "\\%c", *s);
        else if ((unsigned char)*s < 0x20)
            fprintf(f, "\\u%04x", (unsigned char)*s);
        else
            fputc(*s, f);
    }
    fputc('"', f);
}

int main(int argc, char **argv)
{
    re_cfg c;
    en_net net;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim;
    re_result *res;
    char err[512];
    double t0;
    double wall;
    int w;
    int e;
    int rc = parse(&c, argc, argv);
    if (rc)
        return rc;
    memset(&net, 0, sizeof(net));
    if (!c.random) {
        if (c.ini[0])
            read_ini(&c);
        if (en_load(&net, c.weights, c.px ? RE_PX_OBS : TE_OBS, k_act_sizes, RE_HEADS, c.hidden, c.layers,
                    c.align, c.precision, err, sizeof(err))) {
            fprintf(stderr, "weights: %s\n", err);
            return 1;
        }
        fprintf(stderr, "policy %s: obs %d hidden %d layers %d logits %d+1 floats %ld "
                "precision %s\n", c.weights, net.obs, net.hidden, net.layers, net.atn_sum,
                net.file_floats, c.precision == EN_BF16 ? "bf16" : "fp32");
    }
    if (c.frames[0])
        mkdir(c.frames, 0755);
    t0 = now_s();
    sim = load_world(c.input, &ck);
    if (!sim)
        return 1;
    fprintf(stderr, "world loaded in %.2fs\n", now_s() - t0);
    res = (re_result *)mmap(NULL, sizeof(re_result) * (size_t)c.episodes,
                            PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (res == MAP_FAILED)
        return 1;
    memset(res, 0, sizeof(re_result) * (size_t)c.episodes);

    t0 = now_s();
    for (w = 0; w < c.workers; w++) {
        pid_t pid = fork();
        if (pid < 0)
            return 1;
        if (pid == 0) {
            prctl(PR_SET_PDEATHSIG, SIGTERM);
            for (e = w; e < c.episodes; e += c.workers) {
                int st;
                pid_t ch = fork();
                if (ch < 0)
                    _exit(1);
                if (ch == 0) {
                    prctl(PR_SET_PDEATHSIG, SIGTERM);
                    run_episode(sim, &c, &net, e, &res[e]);
                    _exit(0);
                }
                if (waitpid(ch, &st, 0) < 0)
                    _exit(1);
                if (!res[e].finished) {
                    res[e].err = 3;
                    snprintf(res[e].site, sizeof(res[e].site), "episode process died (status %d)",
                             st);
                    res[e].finished = 1;
                }
            }
            _exit(0);
        }
    }
    while (wait(NULL) > 0)
        ;
    wall = now_s() - t0;

    {
        int n = c.episodes;
        double sk = 0, sk2 = 0, tot_k = 0, tot_s = 0, tot_h = 0, tot_d = 0, tot_g = 0,
               tot_t = 0, tot_steps_ticks = 0, tot_ko = 0;
        int errs = 0, deaths = 0, wins = 0;
        double king_left = 0.0, k_near = 0.0, k_tk = 0.0, k_to = 0.0, k_hits = 0.0, k_ticks = 0.0;
        double mean;
        double sd;
        for (e = 0; e < n; e++) {
            re_result *r = &res[e];
            double k = r->steps > 0 ? (double)r->kills * 1000.0 / (double)r->steps : 0.0;
            sk += k;
            sk2 += k * k;
            tot_k += r->kills;
            tot_ko += r->kills_other;
            tot_s += r->steps;
            tot_h += r->hits;
            tot_d += r->dealt;
            tot_g += r->gel;
            tot_t += r->taken;
            tot_steps_ticks += r->ticks;
            errs += r->err != 0;
            deaths += r->dead;
            wins += r->won;
            king_left += r->king_frac;
            k_near += r->king_near;
            k_tk += r->taken_king;
            k_to += r->taken_other;
            k_hits += r->king_touch_hits;
            k_ticks += r->ticks;
        }
        mean = sk / n;
        sd = n > 1 ? sqrt(fmax(0.0, (sk2 - sk * sk / n) / (n - 1))) : 0.0;
        for (e = 0; e < n; e++)
            if (res[e].err)
                fprintf(stderr, "ep %d err %d step %d: %s\n", e, res[e].err, res[e].steps,
                        res[e].site);
        printf("policy=%s episodes=%d workers=%d steps=%d greedy=%d precision=%s\n",
               c.random ? "random" : c.weights, n, c.workers, c.steps, c.greedy,
               c.precision == EN_BF16 ? "bf16" : "fp32");
        printf("kills/1000steps mean=%.3f std=%.3f pooled=%.3f | kills/ep=%.3f hits/ep=%.3f "
               "dealt/ep=%.1f taken/ep=%.1f gel/ep=%.3f steps/ep=%.1f\n",
               mean, sd, tot_s > 0 ? tot_k * 1000.0 / tot_s : 0.0, tot_k / n, tot_h / n,
               tot_d / n, tot_t / n, tot_g / n, tot_s / n);
        printf("error_rate=%.4f (%d/%d) death_rate=%.4f wall=%.2fs eps/s=%.3f steps/s=%.0f "
               "ticks/s=%.0f\n",
               (double)errs / n, errs, n, (double)deaths / n, wall, n / wall, tot_s / wall,
               tot_steps_ticks / wall);
        printf("other kills/ep=%.3f (types other than %d and 5)\n", tot_ko / n, g_boss);
        if (g_waterfall) {
            int32_t wm = 0;
            for (e = 0; e < n; e++)
                if (res[e].wf_max > wm)
                    wm = res[e].wf_max;
            printf("waterfall walk on: most waterfalls found in any episode %d\n", (int)wm);
        }
        if (g_king)
        {
            printf("king: win_rate=%.4f (%d/%d) mean_life_left=%.4f\n", (double)wins / n, wins, n,
                   king_left / n);
            printf("king diag: near(10 tiles) %.3f of ticks | taken/ep contact %.1f other %.1f | "
                   "contact hits/ep %.2f (%.1f per hit)\n", k_ticks > 0 ? k_near / k_ticks : 0.0,
                   k_tk / n, k_to / n, k_hits / n, k_hits > 0 ? k_tk / k_hits : 0.0);
        }
        if (c.json[0]) {
            FILE *f = fopen(c.json, "w");
            if (!f) {
                fprintf(stderr, "cannot write %s\n", c.json);
                return 1;
            }
            fprintf(f, "{\n  \"config\": {\"weights\": ");
            json_str(f, c.random ? "" : c.weights);
            fprintf(f, ", \"random\": %d, \"hidden\": %d, \"layers\": %d, \"precision\": \"%s\", "
                    "\"episodes\": %d, \"workers\": %d, \"steps\": %d, \"seed0\": %d, "
                    "\"greedy\": %d, \"frame_skip\": 4, \"player_full\": %d, \"client\": %d, \"locomotion\": %d, "
                    "\"tile_updates\": 0, \"arena\": 1, \"fence\": %d, \"battle\": %d, \"king\": %d, \"input\": ",
                    c.random, net.hidden, net.layers, c.precision == EN_BF16 ? "bf16" : "fp32",
                    n, c.workers, c.steps, c.seed0, c.greedy, g_player_full, g_player_full && g_client, g_player_full ? 0 : 1,
                    g_fence, g_battle, g_king);
            json_str(f, c.input);
            fprintf(f, "},\n  \"summary\": {\"kills_per_1000_mean\": %.6f, "
                    "\"kills_per_1000_std\": %.6f, \"kills_per_1000_pooled\": %.6f, "
                    "\"kills_per_episode\": %.6f, \"hits_per_episode\": %.6f, "
                    "\"dealt_per_episode\": %.6f, \"taken_per_episode\": %.6f, "
                    "\"gel_per_episode\": %.6f, \"steps_per_episode\": %.3f, "
                    "\"error_rate\": %.6f, \"errors\": %d, \"death_rate\": %.6f, "
                    "\"win_rate\": %.6f, \"king_life_left\": %.6f, "
                    "\"wall_s\": %.3f, \"eps_per_s\": %.4f, \"steps_per_s\": %.1f},\n"
                    "  \"episodes\": [\n",
                    mean, sd, tot_s > 0 ? tot_k * 1000.0 / tot_s : 0.0, tot_k / n, tot_h / n,
                    tot_d / n, tot_t / n, tot_g / n, tot_s / n, (double)errs / n, errs,
                    (double)deaths / n, (double)wins / n, king_left / n, wall, n / wall,
                    tot_s / wall);
            for (e = 0; e < n; e++) {
                re_result *r = &res[e];
                fprintf(f, "    {\"ep\": %d, \"seed\": %d, \"steps\": %d, \"ticks\": %d, "
                        "\"kills\": %.0f, \"kills_other\": %.0f, \"hits\": %.0f, \"dealt\": %.0f, \"taken\": %.0f, "
                        "\"gel\": %.0f, \"dead\": %d, \"won\": %d, \"king_left\": %.4f, \"err\": %d, \"site\": ",
                        e, c.seed0 + e, r->steps, r->ticks, r->kills, r->kills_other, r->hits, r->dealt,
                        r->taken, r->gel, r->dead, r->won, r->king_frac, r->err);
                json_str(f, r->site);
                fprintf(f, ", \"types_seen\": [");
                {
                    int32_t z;
                    for (z = 0; z < r->nseen; z++)
                        fprintf(f, "%s%d", z ? ", " : "", r->seen[z]);
                }
                fprintf(f, "], \"secs\": %.3f}%s\n", r->secs, e + 1 < n ? "," : "");
            }
            fprintf(f, "  ]\n}\n");
            fclose(f);
        }
    }
    return 0;
}
