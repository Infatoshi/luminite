/* real_eval: run a PufferLib-trained policy (or uniform random actions) on
 * the real CPU tick with tick_env's RL settings, and report per-episode
 * kills, hits, damage, gel and unported errors.
 *
 *   real_eval --weights PATH [--hidden H --layers L] [--ini PATH]
 *             [--episodes N] [--workers K] [--steps S] [--seed0 S]
 *             [--greedy 0|1] [--random 0|1] [--frames DIR] [--json OUT]
 *             [--precision bf16|fp32] [--align 8|4] [--input CHECKPOINT]
 *             [--dump-obs PATH]
 *
 * The world checkpoint is loaded once with tick_env's identity and the RL
 * options --locomotion 1 --tile-updates 0 --arena 1. K worker processes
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

#include "eval_net.h"

enum { RE_HEADS = 4, RE_MAX_WORKERS = 32 };
static const int k_act_sizes[RE_HEADS] = {3, 2, 2, 9};

typedef struct {
    int32_t finished;
    int32_t steps;
    int32_t ticks;
    int32_t dead;
    int32_t err;
    float kills;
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
    int hidden;
    int layers;
    int episodes;
    int workers;
    int steps;
    int seed0;
    int greedy;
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
            "[--greedy 0|1] [--frames DIR] [--fence N] [--json OUT] [--precision bf16|fp32] "
            "[--align 8|4] [--input CHECKPOINT] [--dump-obs PATH]\n");
    return 2;
}

static int parse(re_cfg *c, int argc, char **argv)
{
    int i;
    memset(c, 0, sizeof(*c));
    snprintf(c->input, sizeof(c->input), "%s",
             "/home/infatoshi/dev/luminite/out/cs/tick/tape-e0-v1/scenario");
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
        else if (!strcmp(k, "--battle")) g_battle = atoi(v);
        else if (!strcmp(k, "--json")) snprintf(c->json, sizeof(c->json), "%s", v);
        else if (!strcmp(k, "--dump-obs")) snprintf(c->dump_obs, sizeof(c->dump_obs), "%s", v);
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
static tr_tick_sim_t *load_world(const char *input, tr_tick_checkpoint_t *ck)
{
    static tr_ck_arena_t arena;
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
    if (sim->player_count < 1 || !sim->players[0].active) {
        fprintf(stderr, "no local player\n");
        return NULL;
    }
    pin_identity(sim, ck);
    g_locomotion = 1;
    g_tile_updates = 0;
    g_arena = 1;
    sim->tile_updates_frozen = 1;
    {
        tr_world_t *w = &ck->world;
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
                }
            }
        }
    }
    return sim;
}

/* One episode in a forked child; mirrors tick_env episode(). */
static void run_episode(tr_tick_sim_t *sim, const re_cfg *c, const en_net *net, int e,
                        re_result *r)
{
    float obs[TE_OBS];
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
    observe(sim, obs, info, 0, 0, 0);
    gel_prev = info[11];
    if (frames)
        write_frame(sim, c->frames, 0);
    while (r->steps < c->steps) {
        int k;
        int err = 0;
        int dead = 0;
        tr_tick_action_t act;
        memset(a, 0, sizeof(a));
        if (dump)
            fwrite(obs, sizeof(float), TE_OBS, dump);
        if (c->random) {
            for (k = 0; k < RE_HEADS; k++)
                a[k] = (int32_t)(en_rng_next(&rng) % (uint64_t)k_act_sizes[k]);
        } else {
            en_forward(net, &ctx, obs);
            en_act(net, ctx.out, c->greedy, &rng, a);
        }
        a[4] = 0; /* item fixed to hotbar slot 0 */
        for (k = 0; k < 4; k++) {
            int rc;
            make_action(sim, a, &act);
            rc = tr_tick_apply_action(sim, &act);
            if (rc == TR_TICK_OK)
                rc = tr_tick_run_in_world(sim);
            if (rc == TR_TICK_OK)
                rl_locomotion(sim);
            if (rc == TR_TICK_OK) {
                int32_t q;
                for (q = 0; q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++)
                    if (sim->npcs[q].active && sim->npcs[q].catch_item > 0)
                        sim->npcs[q].active = 0;
            }
            sim->players[0].is_controlled_by_film = 0;
            sim->world.ded_serv = 1;
            sim->world.net_mode = 0;
            sim->world.game_menu = 0;
            sim->world.my_player = 0;
            r->ticks++;
            if (rc != TR_TICK_OK) {
                err = rc == TR_TICK_ERR_UNIMPLEMENTED ? 1 : 2;
                break;
            }
            track_step(sim, &tr, &r->dealt, &r->kills, &r->hits, &r->taken);
            if (sim->players[0].dead || sim->players[0].stat_life <= 0) {
                dead = 1;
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
    }
    if (dump)
        fclose(dump);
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
        if (en_load(&net, c.weights, TE_OBS, k_act_sizes, RE_HEADS, c.hidden, c.layers,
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
               tot_t = 0, tot_steps_ticks = 0;
        int errs = 0, deaths = 0;
        double mean;
        double sd;
        for (e = 0; e < n; e++) {
            re_result *r = &res[e];
            double k = r->steps > 0 ? (double)r->kills * 1000.0 / (double)r->steps : 0.0;
            sk += k;
            sk2 += k * k;
            tot_k += r->kills;
            tot_s += r->steps;
            tot_h += r->hits;
            tot_d += r->dealt;
            tot_g += r->gel;
            tot_t += r->taken;
            tot_steps_ticks += r->ticks;
            errs += r->err != 0;
            deaths += r->dead;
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
                    "\"greedy\": %d, \"frame_skip\": 4, \"locomotion\": 1, \"tile_updates\": 0, "
                    "\"arena\": 1, \"fence\": %d, \"battle\": %d, \"input\": ",
                    c.random, net.hidden, net.layers, c.precision == EN_BF16 ? "bf16" : "fp32",
                    n, c.workers, c.steps, c.seed0, c.greedy, g_fence, g_battle);
            json_str(f, c.input);
            fprintf(f, "},\n  \"summary\": {\"kills_per_1000_mean\": %.6f, "
                    "\"kills_per_1000_std\": %.6f, \"kills_per_1000_pooled\": %.6f, "
                    "\"kills_per_episode\": %.6f, \"hits_per_episode\": %.6f, "
                    "\"dealt_per_episode\": %.6f, \"taken_per_episode\": %.6f, "
                    "\"gel_per_episode\": %.6f, \"steps_per_episode\": %.3f, "
                    "\"error_rate\": %.6f, \"errors\": %d, \"death_rate\": %.6f, "
                    "\"wall_s\": %.3f, \"eps_per_s\": %.4f, \"steps_per_s\": %.1f},\n"
                    "  \"episodes\": [\n",
                    mean, sd, tot_s > 0 ? tot_k * 1000.0 / tot_s : 0.0, tot_k / n, tot_h / n,
                    tot_d / n, tot_t / n, tot_g / n, tot_s / n, (double)errs / n, errs,
                    (double)deaths / n, wall, n / wall, tot_s / wall);
            for (e = 0; e < n; e++) {
                re_result *r = &res[e];
                fprintf(f, "    {\"ep\": %d, \"seed\": %d, \"steps\": %d, \"ticks\": %d, "
                        "\"kills\": %.0f, \"hits\": %.0f, \"dealt\": %.0f, \"taken\": %.0f, "
                        "\"gel\": %.0f, \"dead\": %d, \"err\": %d, \"site\": ",
                        e, c.seed0 + e, r->steps, r->ticks, r->kills, r->hits, r->dealt,
                        r->taken, r->gel, r->dead, r->err);
                json_str(f, r->site);
                fprintf(f, ", \"secs\": %.3f}%s\n", r->secs, e + 1 < n ? "," : "");
            }
            fprintf(f, "  ]\n}\n");
            fclose(f);
        }
    }
    return 0;
}
