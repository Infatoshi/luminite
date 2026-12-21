/*
 * luminite.c - Native C11 top-level CLI for Luminite
 * (Terraria 1.4.4.9 bit-exact C engine + native C/CUDA RL stack)
 *
 * Build: cc -std=c11 -O2 -Wall -Wextra -Werror -o out/bin/luminite csrc/cli/luminite.c
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define MAX_ARGS 256
#define MAX_GAUNTLET 16
#define SMALL_BUF 256

static char g_repo_root[PATH_MAX];

/* -------------------------------------------------------------------------- */
/* Help text                                                                  */
/* -------------------------------------------------------------------------- */

static const char HELP_TEXT[] =
    "luminite - Terraria 1.4.4.9 bit-exact C engine + native C/CUDA RL stack\n"
    "\n"
    "Usage:\n"
    "  out/bin/luminite <command> [options]\n"
    "\n"
    "Core Commands:\n"
    "  setup   [--terraria DIR] [--town-json FILE]\n"
    "          Pack assets (out/csrc/pack_atlas), unpack Town.json, build C engine,\n"
    "          viewer/renderer, profiler tools, and native C/CUDA trainer.\n"
    "  gate    [--quick | --custom | --all]\n"
    "          Verify bit-exact parity: make test + oracle/golden/run.sh (--quick),\n"
    "          43 custom live C# oracle scenarios (--custom), or full sweep (--all).\n"
    "  profile [--envs N] [--client 0|1] [--steps N]\n"
    "          Benchmark multi-env C engine throughput (out/csrc/luminite_profile).\n"
    "  train   <config.cfg> [--steps N] [--init W.bin] [--gpu ID] [--out DIR]\n"
    "          Run native C/CUDA RL training inside csrc/nn/ from a config file.\n"
    "  eval    <config.cfg> <weights.bin> [--episodes N] [--zero-obs] [--client 0|1]\n"
    "          [--max-steps N] [--record-best OUT.json] [--gpu ID]\n"
    "          Run strict full-fidelity evaluation (zero fast paths, eval_mode=1).\n"
    "  bc      <config.cfg> --data FILE.lbc --out WEIGHTS.bin [--epochs N] [--lr F]\n"
    "          [--init W.bin] [--gpu ID]\n"
    "          Run native C/CUDA offline behavioral cloning (csrc/nn/src/bc.cu).\n"
    "  render  <trace_or_run> --out FILE [--width 960] [--height 540] [--sfx] [--xray]\n"
    "          Render an episode trace or oracle run via native C renderer/viewer.\n"
    "  batch-render [--envs 128] [--width 160] [--height 120] [--steps 100] [--gpu 0]\n"
    "          [--atlas FILE|none] [--out GRID.png] [--nchw 0|1]\n"
    "          Run the fused batched CUDA sprite renderer across B parallel worlds.\n"
    "  puffer  <train|eval|bench> [options]\n"
    "          Symbolic Puffer mode (integer tile IDs 0..14, zero pixel rendering).\n"
    "  play    [--scenario PATH] [--seed N]\n"
    "          Launch interactive playable C client (out/csrc/luminite_viewer).\n"
    "  help    [command]\n"
    "          Show this summary or detailed help for a subcommand.\n";

static int cmp_cfg_name(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void read_cfg_description(const char *path, char *out, size_t out_sz) {
    out[0] = '\0';
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[512];
    int in_meta = 0;
    while (fgets(line, sizeof(line), f)) {
        char *s = line;
        while (*s && isspace((unsigned char)*s)) s++;
        if (*s == '#' || *s == ';' || *s == '\0') continue;
        if (*s == '[') {
            in_meta = (strncmp(s, "[meta]", 6) == 0);
            continue;
        }
        if (!in_meta) continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char *ke = eq;
        while (ke > s && isspace((unsigned char)ke[-1])) *--ke = '\0';
        if (strcmp(s, "description") != 0) continue;
        char *v = eq + 1;
        while (*v && isspace((unsigned char)*v)) v++;
        char *ve = v + strlen(v);
        while (ve > v && isspace((unsigned char)ve[-1])) *--ve = '\0';
        snprintf(out, out_sz, "%s", v);
        break;
    }
    fclose(f);
}

static void print_help(FILE *fp) {
    fputs(HELP_TEXT, fp);
    char cfg_dir[PATH_MAX + 16];
    snprintf(cfg_dir, sizeof(cfg_dir), "%s/configs", g_repo_root[0] ? g_repo_root : ".");
    DIR *d = opendir(cfg_dir);
    if (!d) return;
    char *names[64];
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < 64) {
        size_t len = strlen(de->d_name);
        if (len <= 4 || strcmp(de->d_name + len - 4, ".cfg") != 0) continue;
        if (strcmp(de->d_name, "default.cfg") == 0) continue;
        names[n] = strdup(de->d_name);
        if (names[n]) n++;
    }
    closedir(d);
    if (n > 0) {
        qsort(names, (size_t)n, sizeof(names[0]), cmp_cfg_name);
        fputs("\nConfigs (configs/*.cfg):\n", fp);
        for (int i = 0; i < n; i++) {
            char full[PATH_MAX + 300], desc[256];
            snprintf(full, sizeof(full), "%s/%s", cfg_dir, names[i]);
            read_cfg_description(full, desc, sizeof(desc));
            char label[300];
            snprintf(label, sizeof(label), "configs/%s", names[i]);
            if (desc[0]) {
                fprintf(fp, "  %-26s %s\n", label, desc);
            } else {
                fprintf(fp, "  %s\n", label);
            }
            free(names[i]);
        }
    }
}

static int print_subcommand_help(const char *topic) {
    if (strcmp(topic, "setup") == 0) {
        fputs("usage: luminite setup [--terraria DIR] [--town-json FILE]\n\n"
              "Extract/pack assets (out/csrc/pack_atlas), unpack Town.json, build C engine,\n"
              "viewer, and native C/CUDA trainer.\n\n"
              "options:\n"
              "  --terraria DIR     Path to Steam Terraria install or Content/ directory\n"
              "  --town-json FILE   Path to en-US Town.json\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "gate") == 0) {
        fputs("usage: luminite gate [--quick | --custom | --all]\n\n"
              "Run bit-exact parity verification gates.\n\n"
              "options:\n"
              "  --quick   Run make test + oracle/golden/run.sh (default)\n"
              "  --custom  Run 43 custom live C# oracle scenarios\n"
              "  --all     Run make test + 2,145-run whole-cache sweep\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "profile") == 0) {
        fputs("usage: luminite profile [--envs N] [--client 0|1] [--steps N] [extra...]\n\n"
              "Run multi-env C throughput profiler (out/csrc/luminite_profile).\n\n"
              "options:\n"
              "  --envs N       Number of parallel environments (maps to --threads)\n"
              "  --client 0|1   0=headless, 1=client-faithful\n"
              "  --steps N      Steps per environment (maps to --ticks)\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "train") == 0) {
        fputs("usage: luminite train <config> [options]\n\n"
              "Run native C/CUDA RL training from a .cfg/.yaml/.ini config.\n\n"
              "positional arguments:\n"
              "  config               Path to config (e.g. configs/prog_t0.cfg or .yaml)\n\n"
              "options:\n"
              "  --steps N            Override total_timesteps\n"
              "  --init FILE          Optional warmstart weights (.bin)\n"
              "  --resume-state FILE  Optional full training state (.state)\n"
              "  --gpu ID             CUDA GPU index (e.g. 0, 1, or cpu)\n"
              "  --out DIR            Output directory for checkpoints and logs\n"
              "  --seed N             Override RNG seed\n"
              "  --envs N             Override vec.total_agents\n"
              "  --buffers N          Override vec.num_buffers\n"
              "  --boss-type N        Boss NPC type override (50/4/222/113)\n"
              "  --hp-schedule STR    Boss reverse-HP schedule (e.g. 25:50:100)\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "eval") == 0) {
        fputs("usage: luminite eval <config> <weights> [options]\n\n"
              "Run strict full-fidelity evaluation (zero fast paths, eval_mode=1).\n\n"
              "positional arguments:\n"
              "  config                 Path to .cfg/.yaml/.ini run config\n"
              "  weights                Path to policy checkpoint (.bin or .pt)\n\n"
              "options:\n"
              "  --episodes N           Number of evaluation episodes\n"
              "  --zero-obs [0|1]       Zero observations before policy forward\n"
              "  --client 0|1           0=headless, 1=client-faithful\n"
              "  --max-steps N          Max steps per episode\n"
              "  --record-best FILE     Write best episode replay trace JSON to path\n"
              "  --gpu ID               CUDA GPU index (or cpu)\n"
              "  --num-envs N           Parallel eval envs\n"
              "  --seed N               Eval RNG seed (default: 42)\n"
              "  --boss-type N          Boss NPC type override (env_mode=2)\n"
              "  --scenario PATH        Single scenario checkpoint override\n"
              "  --scenarios-file PATH  Scenarios list file override\n"
              "  --json-out FILE        Write JSON summary to file\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "bc") == 0) {
        fputs("usage: luminite bc <config> --data FILE.lbc --out WEIGHTS.bin [options]\n\n"
              "Run native C/CUDA offline behavioral cloning (csrc/nn/src/bc.cu).\n\n"
              "positional arguments:\n"
              "  config           Path to .cfg/.yaml/.ini config\n\n"
              "options:\n"
              "  --data FILE      Input LBC1 trajectory file (.lbc) [required]\n"
              "  --out FILE       Output policy weights (.bin) [required]\n"
              "  --epochs N       BC training epochs (default: 20)\n"
              "  --lr F           BC learning rate (default: 0.001)\n"
              "  --init FILE      Optional initial weights (.bin)\n"
              "  --gpu ID         CUDA GPU index\n"
              "  --json-out FILE  Optional JSON metrics path\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "render") == 0) {
        fputs("usage: luminite render <trace_or_run> --out FILE [options]\n\n"
              "Render replay trace or oracle run via native C renderer/viewer.\n\n"
              "positional arguments:\n"
              "  trace_or_run     Path to trace JSON/LTR file or golden run directory\n\n"
              "options:\n"
              "  --out FILE       Output file (.mp4 or .png) [required]\n"
              "  --width N        Output width (default: 960)\n"
              "  --height N       Output height (default: 540)\n"
              "  --sfx            Request SFX mixing (if supported by renderer)\n"
              "  --xray           Enable fullbright x-ray lighting\n"
              "  --atlas FILE     Path to packed sprites.atlas\n"
              "  --ticks N        Limit ticks rendered\n"
              "  --label STR      HUD overlay label\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "play") == 0) {
        fputs("usage: luminite play [--scenario PATH] [--seed N] [extra...]\n\n"
              "Launch interactive playable C client (out/csrc/luminite_viewer).\n\n"
              "options:\n"
              "  --scenario PATH  Scenario checkpoint path\n"
              "  --seed N         World/RNG seed\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "batch-render") == 0) {
        fputs("usage: luminite batch-render [options]\n\n"
              "Run the fused batched CUDA sprite renderer over B parallel live Terraria worlds.\n\n"
              "options:\n"
              "  --envs N           Parallel environments (default: 128)\n"
              "  --width W          Per-env render width (default: 160)\n"
              "  --height H         Per-env render height (default: 120)\n"
              "  --steps N          Timed steps (default: 100)\n"
              "  --gpu ID           CUDA device index (default: 0)\n"
              "  --client 0|1       Terraria lighting (default: 1)\n"
              "  --atlas FILE|none  Packed sprites.atlas or 'none' for procedural colors\n"
              "  --scenario PATH    Single scenario directory\n"
              "  --scenarios PATH   File listing scenario directories\n"
              "  --nchw 0|1         Also emit contiguous [B, 3, H, W] GPU tensor (default: 1)\n"
              "  --out FILE.png     Save contact-sheet PNG of rendered environments\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "puffer") == 0) {
        fputs("usage: luminite puffer <bench|train|eval> [options]\n\n"
              "Symbolic PufferLib-compatible mode (integer tile IDs 0..14, zero rendering).\n\n"
              "actions:\n"
              "  bench [--envs N] [--steps N] [--scenarios PATH]  Benchmark symbolic SPS\n"
              "  train [--steps N] [--gpu ID] [--out DIR] ...     Train with configs/puffer.cfg\n"
              "  eval  <weights.bin> [--episodes N] [--gpu ID]    Eval with configs/puffer.cfg\n",
              stdout);
        return 0;
    }
    if (strcmp(topic, "help") == 0) {
        fputs("usage: luminite help [command]\n\n"
              "Show CLI usage summary or detailed help for a subcommand.\n",
              stdout);
        return 0;
    }
    print_help(stdout);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* String / path / filesystem utilities                                       */
/* -------------------------------------------------------------------------- */

static void copy_str(char *dst, size_t dst_sz, const char *src) {
    if (dst_sz == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= dst_sz) n = dst_sz - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static bool join_path(char *dst, size_t dst_sz, const char *a, const char *b) {
    if (!a || a[0] == '\0') {
        copy_str(dst, dst_sz, b ? b : "");
        return true;
    }
    if (!b || b[0] == '\0') {
        copy_str(dst, dst_sz, a);
        return true;
    }
    size_t la = strlen(a);
    while (la > 1 && a[la - 1] == '/') la--;
    const char *bp = b;
    while (*bp == '/') bp++;
    size_t lb = strlen(bp);
    bool need_slash = !(la == 1 && a[0] == '/');
    size_t total = la + (need_slash ? 1 : 0) + lb;
    if (total >= dst_sz) return false;
    memcpy(dst, a, la);
    size_t pos = la;
    if (need_slash) dst[pos++] = '/';
    memcpy(dst + pos, bp, lb);
    dst[pos + lb] = '\0';
    return true;
}

static bool is_file(const char *path) {
    struct stat st;
    return path && path[0] != '\0' && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static bool is_dir(const char *path) {
    struct stat st;
    return path && path[0] != '\0' && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool is_exec(const char *path) {
    return is_file(path) && access(path, X_OK) == 0;
}

static bool is_symlink_path(const char *path) {
    struct stat st;
    return path && path[0] != '\0' && lstat(path, &st) == 0 && S_ISLNK(st.st_mode);
}

static bool path_exists(const char *path) {
    return path && path[0] != '\0' && access(path, F_OK) == 0;
}

static void expand_user(const char *in, char *out, size_t out_sz) {
    if (!in || in[0] == '\0') {
        out[0] = '\0';
        return;
    }
    if (in[0] == '~' && (in[1] == '/' || in[1] == '\0')) {
        const char *home = getenv("HOME");
        if (home && home[0] != '\0') {
            if (in[1] == '\0') {
                copy_str(out, out_sz, home);
            } else {
                join_path(out, out_sz, home, in + 2);
            }
            return;
        }
    }
    copy_str(out, out_sz, in);
}

static void abs_path(const char *in, char *out, size_t out_sz) {
    char expanded[PATH_MAX];
    expand_user(in, expanded, sizeof(expanded));
    if (expanded[0] == '\0') {
        out[0] = '\0';
        return;
    }
    char resolved[PATH_MAX];
    if (realpath(expanded, resolved) != NULL) {
        copy_str(out, out_sz, resolved);
        return;
    }
    if (expanded[0] == '/') {
        copy_str(out, out_sz, expanded);
        return;
    }
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) != NULL) {
        join_path(out, out_sz, cwd, expanded);
    } else {
        copy_str(out, out_sz, expanded);
    }
}

static void parent_dir(const char *path, char *out, size_t out_sz) {
    copy_str(out, out_sz, path);
    size_t len = strlen(out);
    while (len > 1 && out[len - 1] == '/') out[--len] = '\0';
    char *slash = strrchr(out, '/');
    if (!slash) {
        copy_str(out, out_sz, ".");
    } else if (slash == out) {
        out[1] = '\0';
    } else {
        *slash = '\0';
    }
}

static void basename_no_ext(const char *path, char *out, size_t out_sz) {
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    copy_str(out, out_sz, base);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
}

static bool mkdir_p(const char *path) {
    if (!path || path[0] == '\0') return false;
    char tmp[PATH_MAX];
    copy_str(tmp, sizeof(tmp), path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return false;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return false;
    return true;
}

static bool copy_file_bytes(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    char buf[16384];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    if (ferror(in)) ok = false;
    if (fclose(out) != 0) ok = false;
    fclose(in);
    return ok;
}

static void nproc_str(char *buf, size_t sz) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) n = 8;
    snprintf(buf, sz, "%ld", n);
}

static void timestamp_str(char *buf, size_t sz) {
    time_t now = time(NULL);
    struct tm tm_buf;
    if (localtime_r(&now, &tm_buf) != NULL) {
        strftime(buf, sz, "%Y%m%d-%H%M%S", &tm_buf);
    } else {
        copy_str(buf, sz, "00000000-000000");
    }
}

static bool str_ieq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool starts_with(const char *s, const char *prefix) {
    return s && prefix && strncmp(s, prefix, strlen(prefix)) == 0;
}

static bool starts_with_ci(const char *s, const char *prefix) {
    if (!s || !prefix) return false;
    while (*prefix) {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
        s++;
        prefix++;
    }
    return true;
}

/* -------------------------------------------------------------------------- */
/* Repo root & data path resolution                                           */
/* -------------------------------------------------------------------------- */

static bool is_luminite_root(const char *dir) {
    char p1[PATH_MAX], p2[PATH_MAX];
    return join_path(p1, sizeof(p1), dir, "csrc") &&
           join_path(p2, sizeof(p2), dir, "Makefile") &&
           is_dir(p1) && is_file(p2);
}

static bool walk_up_for_root(const char *start_dir, char *out, size_t out_sz) {
    char cur[PATH_MAX];
    copy_str(cur, sizeof(cur), start_dir);
    for (int depth = 0; depth < 8; depth++) {
        if (is_luminite_root(cur)) {
            copy_str(out, out_sz, cur);
            return true;
        }
        char next[PATH_MAX];
        parent_dir(cur, next, sizeof(next));
        if (strcmp(next, cur) == 0) break;
        copy_str(cur, sizeof(cur), next);
    }
    return false;
}

static void init_repo_root(const char *argv0) {
    const char *env_root = getenv("LUMINITE_ROOT");
    if (env_root && env_root[0] != '\0' && is_dir(env_root)) {
        abs_path(env_root, g_repo_root, sizeof(g_repo_root));
        return;
    }

    char exe_path[PATH_MAX] = {0};
#if defined(__APPLE__)
    uint32_t sz = (uint32_t)sizeof(exe_path);
    if (_NSGetExecutablePath(exe_path, &sz) == 0) {
        char real_exe[PATH_MAX];
        if (realpath(exe_path, real_exe) != NULL) {
            copy_str(exe_path, sizeof(exe_path), real_exe);
        }
    }
#elif defined(__linux__)
    ssize_t len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (len > 0) exe_path[len] = '\0';
#endif
    if (exe_path[0] == '\0' && argv0 && argv0[0] != '\0') {
        abs_path(argv0, exe_path, sizeof(exe_path));
    }

    if (exe_path[0] != '\0') {
        char exe_dir[PATH_MAX];
        parent_dir(exe_path, exe_dir, sizeof(exe_dir));
        if (walk_up_for_root(exe_dir, g_repo_root, sizeof(g_repo_root))) {
            return;
        }
    }

    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) != NULL) {
        if (walk_up_for_root(cwd, g_repo_root, sizeof(g_repo_root))) {
            return;
        }
        copy_str(g_repo_root, sizeof(g_repo_root), cwd);
    } else {
        copy_str(g_repo_root, sizeof(g_repo_root), ".");
    }
}

static void resolve_data_path(const char *path_str, char *out, size_t out_sz) {
    if (!path_str || path_str[0] == '\0') {
        out[0] = '\0';
        return;
    }
    char expanded[PATH_MAX];
    expand_user(path_str, expanded, sizeof(expanded));
    if (expanded[0] == '/') {
        copy_str(out, out_sz, expanded);
        return;
    }

    char cand[PATH_MAX];
    if (join_path(cand, sizeof(cand), g_repo_root, expanded) && path_exists(cand)) {
        abs_path(cand, out, out_sz);
        return;
    }

    const char *rel_no_out = starts_with(expanded, "out/") ? expanded + 4 : expanded;
    const char *data_root = getenv("LUMINITE_DATA_ROOT");
    if (data_root && data_root[0] != '\0') {
        if (join_path(cand, sizeof(cand), data_root, expanded) && path_exists(cand)) {
            abs_path(cand, out, out_sz);
            return;
        }
        if (join_path(cand, sizeof(cand), data_root, rel_no_out) && path_exists(cand)) {
            abs_path(cand, out, out_sz);
            return;
        }
    }

    if (starts_with(rel_no_out, "worldbank/") || starts_with(rel_no_out, "bossbank/")) {
        if (join_path(cand, sizeof(cand), "/data/luminite_runs", rel_no_out) &&
            path_exists(cand)) {
            abs_path(cand, out, out_sz);
            return;
        }
    }

    join_path(cand, sizeof(cand), g_repo_root, expanded);
    abs_path(cand, out, out_sz);
}

static bool find_town_json(const char *explicit_path, char *out, size_t out_sz) {
    if (explicit_path && explicit_path[0] != '\0') {
        abs_path(explicit_path, out, out_sz);
        if (!is_file(out)) {
            fprintf(stderr, "Error: --town-json not found: %s\n", out);
            out[0] = '\0';
            return false;
        }
        return true;
    }
    const char *env_town = getenv("TOWN_NAMES_JSON");
    if (env_town && env_town[0] != '\0' && is_file(env_town)) {
        copy_str(out, out_sz, env_town);
        return true;
    }
    char cand[PATH_MAX];
    if (join_path(cand, sizeof(cand), g_repo_root, "out/Town.json") && is_file(cand)) {
        copy_str(out, out_sz, cand);
        return true;
    }
    if (join_path(cand, sizeof(cand), g_repo_root,
                  "cs/tModLoader/src/tModLoader/Terraria/Localization/Content/en-US/Town.json") &&
        is_file(cand)) {
        copy_str(out, out_sz, cand);
        return true;
    }
    resolve_data_path("out/Town.json", cand, sizeof(cand));
    if (is_file(cand)) {
        copy_str(out, out_sz, cand);
        return true;
    }
    out[0] = '\0';
    return true;
}

static void find_atlas(const char *explicit_path, char *out, size_t out_sz) {
    if (explicit_path && explicit_path[0] != '\0') {
        abs_path(explicit_path, out, out_sz);
        return;
    }
    char cand[PATH_MAX];
    if (join_path(cand, sizeof(cand), g_repo_root, "out/sprites.atlas") && is_file(cand)) {
        copy_str(out, out_sz, cand);
        return;
    }
    resolve_data_path("out/sprites.atlas", cand, sizeof(cand));
    if (is_file(cand)) {
        copy_str(out, out_sz, cand);
        return;
    }
    if (is_file("/tmp/luminite_renders/sprites.atlas")) {
        copy_str(out, out_sz, "/tmp/luminite_renders/sprites.atlas");
        return;
    }
    out[0] = '\0';
}

static void default_scenario(char *out, size_t out_sz) {
    char cand[PATH_MAX];
    if (join_path(cand, sizeof(cand), g_repo_root,
                  "out/golden/golden/scen/base-v2/scenario") &&
        path_exists(cand)) {
        copy_str(out, out_sz, cand);
        return;
    }
    resolve_data_path("out/golden/golden/scen/base-v2/scenario", cand, sizeof(cand));
    if (path_exists(cand)) {
        copy_str(out, out_sz, cand);
        return;
    }
    out[0] = '\0';
}

static void apply_gpu_env(const char *gpu_arg, char *device_out, size_t device_sz) {
    if (!gpu_arg || gpu_arg[0] == '\0') {
        copy_str(device_out, device_sz, "cuda:0");
        return;
    }
    if (str_ieq(gpu_arg, "cpu") || str_ieq(gpu_arg, "none") || strcmp(gpu_arg, "-1") == 0) {
        setenv("CUDA_VISIBLE_DEVICES", "", 1);
        copy_str(device_out, device_sz, "cpu");
        return;
    }
    const char *g = gpu_arg;
    if (starts_with_ci(g, "cuda:")) g += 5;
    setenv("CUDA_VISIBLE_DEVICES", g, 1);
    copy_str(device_out, device_sz, "cuda:0");
}

/* -------------------------------------------------------------------------- */
/* Process execution helpers                                                  */
/* -------------------------------------------------------------------------- */

typedef struct {
    char *items[MAX_ARGS];
    int count;
} ArgVec;

static void av_init(ArgVec *av) {
    av->count = 0;
    av->items[0] = NULL;
}

static void av_push(ArgVec *av, const char *s) {
    if (av->count >= MAX_ARGS - 1) {
        fprintf(stderr, "Error: too many arguments\n");
        exit(1);
    }
    char *dup = strdup(s);
    if (!dup) {
        perror("strdup");
        exit(1);
    }
    av->items[av->count++] = dup;
    av->items[av->count] = NULL;
}

static void av_push_int(ArgVec *av, int v) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%d", v);
    av_push(av, buf);
}

static void av_push_kv(ArgVec *av, const char *k, const char *v) {
    av_push(av, k);
    av_push(av, v);
}

static void av_push_kv_int(ArgVec *av, const char *k, int v) {
    av_push(av, k);
    av_push_int(av, v);
}

static void av_free(ArgVec *av) {
    for (int i = 0; i < av->count; i++) {
        free(av->items[i]);
    }
    av->count = 0;
    av->items[0] = NULL;
}

static void print_cmd(const ArgVec *av) {
    fputs("[luminite] $", stdout);
    for (int i = 0; i < av->count; i++) {
        fputc(' ', stdout);
        fputs(av->items[i], stdout);
    }
    fputc('\n', stdout);
    fflush(stdout);
}

static int run_cmd(const ArgVec *av, const char *cwd) {
    print_cmd(av);
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return 1;
    }
    if (pid == 0) {
        if (cwd && cwd[0] != '\0' && chdir(cwd) != 0) {
            perror("chdir");
            _exit(127);
        }
        execvp(av->items[0], av->items);
        fprintf(stderr, "Error: failed to exec %s: %s\n", av->items[0], strerror(errno));
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            perror("waitpid");
            return 1;
        }
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}

static int exec_cmd(const ArgVec *av, const char *cwd) {
    print_cmd(av);
    if (cwd && cwd[0] != '\0' && chdir(cwd) != 0) {
        perror("chdir");
        return 1;
    }
    execvp(av->items[0], av->items);
    fprintf(stderr, "Error: failed to exec %s: %s\n", av->items[0], strerror(errno));
    return 127;
}

/* -------------------------------------------------------------------------- */
/* Lightweight .cfg / .ini / .yaml config metadata parser                     */
/* -------------------------------------------------------------------------- */

typedef struct {
    int boss_type;
    char name[SMALL_BUF];
    char scenarios_file[PATH_MAX];
    char holdout_file[PATH_MAX];
} GauntletStage;

typedef struct {
    char name[SMALL_BUF];
    char mode[64];

    /* [env] */
    int env_mode;
    int boss_type;
    int seed;
    int env_max_steps;
    char scenarios_file[PATH_MAX];
    char holdout_file[PATH_MAX];
    bool has_goexplore_p_end;
    char goexplore_p_end[64];
    char goexplore_anneal_steps[64];

    /* [eval] */
    bool has_eval_every_steps;
    int eval_every_steps;
    bool has_eval_episodes;
    int eval_episodes;
    bool has_eval_num_envs;
    int eval_num_envs;
    bool has_eval_num_buffers;
    int eval_num_buffers;
    bool has_eval_client;
    int eval_client;
    bool has_eval_max_steps;
    int eval_max_steps;

    /* [boss] */
    char hp_schedule[SMALL_BUF];
    char ratchet_kill_rate[64];
    int ratchet_window;
    GauntletStage gauntlet[MAX_GAUNTLET];
    int gauntlet_count;
} RunConfigMeta;

static void strip_comment_and_trim(char *line) {
    bool in_s = false, in_d = false;
    for (char *p = line; *p; p++) {
        if (*p == '\'' && !in_d) {
            in_s = !in_s;
        } else if (*p == '"' && !in_s) {
            in_d = !in_d;
        } else if (*p == '#' && !in_s && !in_d) {
            *p = '\0';
            break;
        }
    }
    size_t len = strlen(line);
    while (len > 0 && isspace((unsigned char)line[len - 1])) {
        line[--len] = '\0';
    }
}

static char *trim_ws_and_quotes(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
    if (len >= 2 && ((s[0] == '"' && s[len - 1] == '"') ||
                     (s[0] == '\'' && s[len - 1] == '\''))) {
        s[len - 1] = '\0';
        s++;
    }
    return s;
}

static bool parse_config_meta(const char *config_path, RunConfigMeta *m) {
    memset(m, 0, sizeof(*m));
    m->env_mode = 1;
    m->boss_type = 50;
    m->seed = 42;
    m->env_max_steps = 4500;
    copy_str(m->hp_schedule, sizeof(m->hp_schedule), "100");
    copy_str(m->ratchet_kill_rate, sizeof(m->ratchet_kill_rate), "0.5");
    m->ratchet_window = 20;

    FILE *fp = fopen(config_path, "r");
    if (!fp) {
        fprintf(stderr, "Error: config file not found: %s\n", config_path);
        return false;
    }

    char section[64] = "";
    bool in_gauntlet = false;
    char line[4096];

    while (fgets(line, sizeof(line), fp) != NULL) {
        strip_comment_and_trim(line);
        if (line[0] == '\0') continue;

        int indent = 0;
        while (line[indent] == ' ' || line[indent] == '\t') indent++;
        char *p = line + indent;
        if (*p == '\0') continue;

        /* INI/CFG [section] header */
        if (p[0] == '[') {
            char *end = strchr(p, ']');
            if (end) {
                *end = '\0';
                copy_str(section, sizeof(section), trim_ws_and_quotes(p + 1));
                in_gauntlet = false;
                continue;
            }
        }

        /* YAML list item under boss.gauntlet */
        if (in_gauntlet && indent > 0 && p[0] == '-' && (p[1] == ' ' || p[1] == '\t')) {
            if (m->gauntlet_count < MAX_GAUNTLET) {
                GauntletStage *st = &m->gauntlet[m->gauntlet_count++];
                memset(st, 0, sizeof(*st));
                st->boss_type = 50;
                p += 2;
                while (*p == ' ' || *p == '\t') p++;
                char *sep = strchr(p, ':');
                if (sep) {
                    *sep = '\0';
                    char *k = trim_ws_and_quotes(p);
                    char *v = trim_ws_and_quotes(sep + 1);
                    if (strcmp(k, "boss_type") == 0) st->boss_type = atoi(v);
                    else if (strcmp(k, "name") == 0) copy_str(st->name, sizeof(st->name), v);
                    else if (strcmp(k, "scenarios_file") == 0)
                        copy_str(st->scenarios_file, sizeof(st->scenarios_file), v);
                    else if (strcmp(k, "holdout_file") == 0)
                        copy_str(st->holdout_file, sizeof(st->holdout_file), v);
                }
            }
            continue;
        }

        /* Find key/value separator (':' for YAML, '=' for INI/CFG) */
        char *eq = strchr(p, '=');
        char *colon = strchr(p, ':');
        char *sep = NULL;
        if (eq && (!colon || eq < colon)) {
            sep = eq;
        } else if (colon) {
            sep = colon;
        }
        if (!sep) continue;

        *sep = '\0';
        char *k = trim_ws_and_quotes(p);
        char *v = trim_ws_and_quotes(sep + 1);

        /* Top-level YAML section header (e.g. "env:" with empty value) */
        if (indent == 0 && sep == colon && v[0] == '\0') {
            copy_str(section, sizeof(section), k);
            in_gauntlet = false;
            continue;
        }

        /* Nested "gauntlet:" under "boss" */
        if (strcmp(section, "boss") == 0 && strcmp(k, "gauntlet") == 0 && v[0] == '\0') {
            in_gauntlet = true;
            continue;
        }

        /* Continuation fields of current gauntlet item */
        if (in_gauntlet && indent >= 4 && m->gauntlet_count > 0) {
            GauntletStage *st = &m->gauntlet[m->gauntlet_count - 1];
            if (strcmp(k, "boss_type") == 0) st->boss_type = atoi(v);
            else if (strcmp(k, "name") == 0) copy_str(st->name, sizeof(st->name), v);
            else if (strcmp(k, "scenarios_file") == 0)
                copy_str(st->scenarios_file, sizeof(st->scenarios_file), v);
            else if (strcmp(k, "holdout_file") == 0)
                copy_str(st->holdout_file, sizeof(st->holdout_file), v);
            continue;
        }

        if (indent == 0 && sep == colon) {
            section[0] = '\0';
            in_gauntlet = false;
        } else if (indent <= 2 && strcmp(section, "boss") == 0) {
            in_gauntlet = false;
        }

        if (section[0] == '\0') {
            if (strcmp(k, "name") == 0) copy_str(m->name, sizeof(m->name), v);
            else if (strcmp(k, "mode") == 0) copy_str(m->mode, sizeof(m->mode), v);
        } else if (strcmp(section, "env") == 0) {
            if (strcmp(k, "env_mode") == 0) m->env_mode = atoi(v);
            else if (strcmp(k, "boss_type") == 0) m->boss_type = atoi(v);
            else if (strcmp(k, "seed") == 0) m->seed = atoi(v);
            else if (strcmp(k, "max_steps") == 0) m->env_max_steps = atoi(v);
            else if (strcmp(k, "scenarios_file") == 0)
                copy_str(m->scenarios_file, sizeof(m->scenarios_file), v);
            else if (strcmp(k, "holdout_file") == 0)
                copy_str(m->holdout_file, sizeof(m->holdout_file), v);
            else if (strcmp(k, "goexplore_p_end") == 0) {
                m->has_goexplore_p_end = true;
                copy_str(m->goexplore_p_end, sizeof(m->goexplore_p_end), v);
            } else if (strcmp(k, "goexplore_anneal_steps") == 0) {
                copy_str(m->goexplore_anneal_steps, sizeof(m->goexplore_anneal_steps), v);
            }
        } else if (strcmp(section, "eval") == 0) {
            if (strcmp(k, "every_steps") == 0) {
                m->has_eval_every_steps = true;
                m->eval_every_steps = atoi(v);
            } else if (strcmp(k, "episodes") == 0) {
                m->has_eval_episodes = true;
                m->eval_episodes = atoi(v);
            } else if (strcmp(k, "num_envs") == 0) {
                m->has_eval_num_envs = true;
                m->eval_num_envs = atoi(v);
            } else if (strcmp(k, "num_buffers") == 0) {
                m->has_eval_num_buffers = true;
                m->eval_num_buffers = atoi(v);
            } else if (strcmp(k, "client") == 0) {
                m->has_eval_client = true;
                m->eval_client = atoi(v);
            } else if (strcmp(k, "max_steps") == 0) {
                m->has_eval_max_steps = true;
                m->eval_max_steps = atoi(v);
            }
        } else if (strcmp(section, "boss") == 0) {
            if (strcmp(k, "hp_schedule") == 0) copy_str(m->hp_schedule, sizeof(m->hp_schedule), v);
            else if (strcmp(k, "ratchet_kill_rate") == 0)
                copy_str(m->ratchet_kill_rate, sizeof(m->ratchet_kill_rate), v);
            else if (strcmp(k, "ratchet_window") == 0) m->ratchet_window = atoi(v);
        }
    }

    fclose(fp);
    if (m->name[0] == '\0') {
        basename_no_ext(config_path, m->name, sizeof(m->name));
    }
    if (m->mode[0] == '\0') {
        copy_str(m->mode, sizeof(m->mode), m->env_mode == 2 ? "boss" : "prog");
    }
    return true;
}

static bool resolve_config_path(const char *arg, char *out, size_t out_sz) {
    char expanded[PATH_MAX];
    expand_user(arg, expanded, sizeof(expanded));
    if (is_file(expanded)) {
        abs_path(expanded, out, out_sz);
        return true;
    }
    if (expanded[0] != '/') {
        char cand[PATH_MAX];
        if (join_path(cand, sizeof(cand), g_repo_root, expanded) && is_file(cand)) {
            abs_path(cand, out, out_sz);
            return true;
        }
    }
    abs_path(expanded, out, out_sz);
    return is_file(out);
}

/* -------------------------------------------------------------------------- */
/* Option parsing helpers                                                     */
/* -------------------------------------------------------------------------- */

static bool match_opt_val(int argc, char **argv, int *idx, const char *flag, const char **val) {
    const char *a = argv[*idx];
    size_t flen = strlen(flag);
    if (strcmp(a, flag) == 0) {
        if (*idx + 1 >= argc) {
            fprintf(stderr, "Error: %s requires a value\n", flag);
            exit(2);
        }
        *val = argv[++(*idx)];
        return true;
    }
    if (strncmp(a, flag, flen) == 0 && a[flen] == '=') {
        *val = a + flen + 1;
        return true;
    }
    return false;
}

static int parse_int_or_die(const char *flag, const char *s) {
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!s || s[0] == '\0' || !end || *end != '\0') {
        fprintf(stderr, "Error: invalid integer for %s: %s\n", flag, s ? s : "");
        exit(2);
    }
    return (int)v;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: setup (ZERO Python)                                            */
/* -------------------------------------------------------------------------- */

static int cmd_setup(int argc, char **argv) {
    const char *terraria = "";
    const char *town_json = "";

    for (int i = 0; i < argc; i++) {
        const char *val = NULL;
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            return print_subcommand_help("setup");
        } else if (match_opt_val(argc, argv, &i, "--terraria", &val)) {
            terraria = val;
        } else if (match_opt_val(argc, argv, &i, "--town-json", &val)) {
            town_json = val;
        } else {
            fprintf(stderr, "Error: unknown option for setup: %s\n", argv[i]);
            return 2;
        }
    }

    char jobs_num[32], jobs_flag[48];
    nproc_str(jobs_num, sizeof(jobs_num));
    snprintf(jobs_flag, sizeof(jobs_flag), "-j%s", jobs_num);

    char csrc_dir[PATH_MAX];
    join_path(csrc_dir, sizeof(csrc_dir), g_repo_root, "csrc");

    /* 1. Populate out/Town.json if found or supplied */
    char town_src[PATH_MAX];
    if (!find_town_json(town_json, town_src, sizeof(town_src))) {
        return 1;
    }
    char out_town[PATH_MAX];
    join_path(out_town, sizeof(out_town), g_repo_root, "out/Town.json");
    if (town_src[0] != '\0') {
        char out_dir[PATH_MAX];
        parent_dir(out_town, out_dir, sizeof(out_dir));
        mkdir_p(out_dir);
        char abs_src[PATH_MAX], abs_dst[PATH_MAX];
        abs_path(town_src, abs_src, sizeof(abs_src));
        abs_path(out_town, abs_dst, sizeof(abs_dst));
        if (strcmp(abs_src, abs_dst) != 0) {
            if (!copy_file_bytes(abs_src, abs_dst)) {
                fprintf(stderr, "Error: failed to copy %s -> %s\n", abs_src, abs_dst);
                return 1;
            }
            printf("[luminite] unpacked Town.json -> %s\n", abs_dst);
            fflush(stdout);
        }
        setenv("TOWN_NAMES_JSON", out_town, 1);
    } else {
        fprintf(stderr,
                "[luminite] warning: Town.json not found; pass --town-json FILE or see docs/SETUP.md\n");
    }

    char town_make_arg[PATH_MAX + 32];
    town_make_arg[0] = '\0';
    if (is_file(out_town)) {
        snprintf(town_make_arg, sizeof(town_make_arg), "TOWN_NAMES_JSON=%s", out_town);
    }

    /* 2. Pack sprite atlas natively via out/csrc/pack_atlas */
    char pack_atlas_bin[PATH_MAX];
    join_path(pack_atlas_bin, sizeof(pack_atlas_bin), g_repo_root, "out/csrc/pack_atlas");
    if (is_exec(pack_atlas_bin)) {
        ArgVec av;
        av_init(&av);
        av_push(&av, pack_atlas_bin);
        av_push(&av, "setup");
        if (terraria[0] != '\0') {
            char abs_terr[PATH_MAX];
            abs_path(terraria, abs_terr, sizeof(abs_terr));
            av_push_kv(&av, "--terraria", abs_terr);
        }
        if (is_file(out_town)) {
            av_push_kv(&av, "--town-json", out_town);
        }
        int rc = run_cmd(&av, g_repo_root);
        av_free(&av);
        if (rc != 0) return rc;
    } else if (terraria[0] != '\0') {
        char bootstrap_mk[PATH_MAX];
        join_path(bootstrap_mk, sizeof(bootstrap_mk), g_repo_root, "oracle/bootstrap/Makefile");
        if (is_file(bootstrap_mk)) {
            char abs_terr[PATH_MAX];
            abs_path(terraria, abs_terr, sizeof(abs_terr));
            char tc_arg[PATH_MAX + 32];
            snprintf(tc_arg, sizeof(tc_arg), "TERRARIA_CONTENT=%s", abs_terr);
            ArgVec av;
            av_init(&av);
            av_push(&av, "make");
            av_push_kv(&av, "-C", "oracle/bootstrap");
            av_push(&av, "assets");
            av_push(&av, tc_arg);
            int rc = run_cmd(&av, g_repo_root);
            av_free(&av);
            if (rc != 0) return rc;
        }
    }

    /* 3. Unpack committed golden test data */
    char testdata_sh[PATH_MAX];
    join_path(testdata_sh, sizeof(testdata_sh), g_repo_root, "oracle/golden/testdata.sh");
    if (is_file(testdata_sh)) {
        ArgVec av;
        av_init(&av);
        av_push(&av, "bash");
        av_push(&av, testdata_sh);
        int rc = run_cmd(&av, g_repo_root);
        av_free(&av);
        if (rc != 0) return rc;
    }

    /* 4. Build csrc core + libluminite_env.so + viewer */
    {
        ArgVec av;
        av_init(&av);
        av_push(&av, "make");
        av_push(&av, jobs_flag);
        av_push_kv(&av, "-C", csrc_dir);
        if (town_make_arg[0] != '\0') av_push(&av, town_make_arg);
        int rc = run_cmd(&av, g_repo_root);
        av_free(&av);
        if (rc != 0) return rc;
    }
    {
        ArgVec av;
        av_init(&av);
        av_push(&av, "make");
        av_push(&av, jobs_flag);
        av_push_kv(&av, "-C", csrc_dir);
        if (town_make_arg[0] != '\0') av_push(&av, town_make_arg);
        av_push(&av, "mt-env-lib");
        int rc = run_cmd(&av, g_repo_root);
        av_free(&av);
        if (rc != 0) return rc;
    }
    {
        ArgVec av;
        av_init(&av);
        av_push(&av, "make");
        av_push(&av, jobs_flag);
        av_push_kv(&av, "-C", csrc_dir);
        if (town_make_arg[0] != '\0') av_push(&av, town_make_arg);
        av_push(&av, "viewer");
        int rc = run_cmd(&av, g_repo_root);
        av_free(&av);
        if (rc != 0) return rc;
    }

    /* 5. Build native C/CUDA trainer (out/csrc/nn) */
    {
        ArgVec av;
        av_init(&av);
        av_push(&av, "make");
        av_push(&av, jobs_flag);
        av_push_kv(&av, "-C", "csrc");
        if (town_make_arg[0] != '\0') av_push(&av, town_make_arg);
        av_push(&av, "nn");
        int rc = run_cmd(&av, g_repo_root);
        av_free(&av);
        return rc;
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: gate (ZERO Python)                                             */
/* -------------------------------------------------------------------------- */

static int cmd_gate(int argc, char **argv) {
    bool opt_quick = false;
    bool opt_custom = false;
    bool opt_all = false;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            return print_subcommand_help("gate");
        } else if (strcmp(argv[i], "--quick") == 0) {
            opt_quick = true;
        } else if (strcmp(argv[i], "--custom") == 0) {
            opt_custom = true;
        } else if (strcmp(argv[i], "--all") == 0) {
            opt_all = true;
        } else {
            fprintf(stderr, "Error: unknown option for gate: %s\n", argv[i]);
            return 2;
        }
    }

    int chosen = (opt_quick ? 1 : 0) + (opt_custom ? 1 : 0) + (opt_all ? 1 : 0);
    if (chosen > 1) {
        fprintf(stderr, "Error: --quick, --custom, and --all are mutually exclusive\n");
        return 2;
    }
    const char *mode = opt_all ? "all" : (opt_custom ? "custom" : "quick");

    char jobs_num[32], jobs_flag[48];
    nproc_str(jobs_num, sizeof(jobs_num));
    snprintf(jobs_flag, sizeof(jobs_flag), "-j%s", jobs_num);

    char town_path[PATH_MAX];
    find_town_json("", town_path, sizeof(town_path));
    char town_make_arg[PATH_MAX + 32];
    town_make_arg[0] = '\0';
    if (town_path[0] != '\0') {
        snprintf(town_make_arg, sizeof(town_make_arg), "TOWN_NAMES_JSON=%s", town_path);
    }

    if (strcmp(mode, "quick") == 0 || strcmp(mode, "all") == 0) {
        char tick_dir[PATH_MAX];
        join_path(tick_dir, sizeof(tick_dir), g_repo_root, "out/cs/tick");
        if (is_symlink_path(tick_dir)) {
            char csrc_dir[PATH_MAX];
            join_path(csrc_dir, sizeof(csrc_dir), g_repo_root, "csrc");
            ArgVec av;
            av_init(&av);
            av_push(&av, "make");
            av_push(&av, jobs_flag);
            av_push_kv(&av, "-C", csrc_dir);
            if (town_make_arg[0] != '\0') av_push(&av, town_make_arg);
            av_push(&av, "test");
            int rc = run_cmd(&av, g_repo_root);
            av_free(&av);
            if (rc != 0) return rc;

            char golden_sh[PATH_MAX];
            join_path(golden_sh, sizeof(golden_sh), g_repo_root, "oracle/golden/run.sh");
            if (is_file(golden_sh)) {
                av_init(&av);
                av_push(&av, "bash");
                av_push(&av, golden_sh);
                rc = run_cmd(&av, g_repo_root);
                av_free(&av);
                if (rc != 0) return rc;
            }
        } else {
            ArgVec av;
            av_init(&av);
            av_push(&av, "make");
            av_push(&av, jobs_flag);
            if (town_make_arg[0] != '\0') av_push(&av, town_make_arg);
            av_push(&av, "test");
            int rc = run_cmd(&av, g_repo_root);
            av_free(&av);
            if (rc != 0) return rc;
        }
        if (strcmp(mode, "quick") == 0) return 0;
    }

    char sweep_sh[PATH_MAX];
    join_path(sweep_sh, sizeof(sweep_sh), g_repo_root, "oracle/parity/run-sweep.sh");
    if (!is_file(sweep_sh)) {
        join_path(sweep_sh, sizeof(sweep_sh), g_repo_root, "scripts/run-sweep.sh");
    }
    if (!is_file(sweep_sh)) {
        fprintf(stderr, "Error: sweep script not found (checked oracle/parity/run-sweep.sh)\n");
        return 1;
    }

    if (!getenv("SNAPBASE")) {
        setenv("SNAPBASE", "/data/luminite_parity/port-snap", 0);
    }
    if (town_path[0] != '\0') {
        setenv("TOWN_NAMES_JSON", town_path, 0);
    }
    if (strcmp(mode, "custom") == 0) {
        setenv("RUNS", "^custom", 1);
    }

    char stamp[64], rel_table[256], out_table[PATH_MAX], table_dir[PATH_MAX];
    timestamp_str(stamp, sizeof(stamp));
    snprintf(rel_table, sizeof(rel_table), "out/gate/%s-%s/table.txt", mode, stamp);
    join_path(out_table, sizeof(out_table), g_repo_root, rel_table);
    parent_dir(out_table, table_dir, sizeof(table_dir));
    mkdir_p(table_dir);

    ArgVec av;
    av_init(&av);
    av_push(&av, "bash");
    av_push(&av, sweep_sh);
    av_push(&av, g_repo_root);
    av_push(&av, out_table);
    int rc = exec_cmd(&av, g_repo_root);
    av_free(&av);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: profile (ZERO Python)                                          */
/* -------------------------------------------------------------------------- */

static int cmd_profile(int argc, char **argv) {
    bool has_envs = false, has_client = false, has_steps = false;
    int envs = 0, client = 0, steps = 0;
    ArgVec extra;
    av_init(&extra);

    for (int i = 0; i < argc; i++) {
        const char *val = NULL;
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            av_free(&extra);
            return print_subcommand_help("profile");
        } else if (match_opt_val(argc, argv, &i, "--envs", &val)) {
            envs = parse_int_or_die("--envs", val);
            has_envs = true;
        } else if (match_opt_val(argc, argv, &i, "--client", &val)) {
            client = parse_int_or_die("--client", val);
            if (client != 0 && client != 1) {
                fprintf(stderr, "Error: --client must be 0 or 1\n");
                av_free(&extra);
                return 2;
            }
            has_client = true;
        } else if (match_opt_val(argc, argv, &i, "--steps", &val)) {
            steps = parse_int_or_die("--steps", val);
            has_steps = true;
        } else {
            av_push(&extra, argv[i]);
        }
    }

    char bin_path[PATH_MAX];
    join_path(bin_path, sizeof(bin_path), g_repo_root, "out/csrc/luminite_profile");
    if (!is_exec(bin_path)) {
        char jobs_num[32], jobs_flag[48], csrc_dir[PATH_MAX], town_path[PATH_MAX];
        nproc_str(jobs_num, sizeof(jobs_num));
        snprintf(jobs_flag, sizeof(jobs_flag), "-j%s", jobs_num);
        join_path(csrc_dir, sizeof(csrc_dir), g_repo_root, "csrc");
        find_town_json("", town_path, sizeof(town_path));
        if (town_path[0] != '\0') setenv("TOWN_NAMES_JSON", town_path, 0);

        ArgVec build;
        av_init(&build);
        av_push(&build, "make");
        av_push(&build, jobs_flag);
        av_push_kv(&build, "-C", csrc_dir);
        av_push(&build, "luminite_profile");
        int rc = run_cmd(&build, g_repo_root);
        av_free(&build);
        if (rc != 0 && !is_exec(bin_path)) {
            fprintf(stderr,
                    "Error: %s not built. Run `out/bin/luminite setup` or `make -C csrc luminite_profile`.\n",
                    bin_path);
            av_free(&extra);
            return 1;
        }
    }

    bool has_scen = false;
    for (int i = 0; i < extra.count; i++) {
        if (strcmp(extra.items[i], "--scenario") == 0 ||
            starts_with(extra.items[i], "--scenario=")) {
            has_scen = true;
            break;
        }
    }

    ArgVec av;
    av_init(&av);
    av_push(&av, bin_path);
    if (!has_scen) {
        char scen[PATH_MAX];
        default_scenario(scen, sizeof(scen));
        if (scen[0] != '\0') av_push_kv(&av, "--scenario", scen);
    }
    if (has_envs) av_push_kv_int(&av, "--threads", envs);
    if (has_client) av_push_kv_int(&av, "--client", client);
    if (has_steps) av_push_kv_int(&av, "--ticks", steps);
    for (int i = 0; i < extra.count; i++) {
        av_push(&av, extra.items[i]);
    }
    av_free(&extra);

    int rc = exec_cmd(&av, g_repo_root);
    av_free(&av);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: train (dispatches to csrc/nn/scripts/train_{prog,boss}.py)     */
/* -------------------------------------------------------------------------- */

static int cmd_train(int argc, char **argv) {
    const char *config_arg = NULL;
    bool has_steps = false, has_seed = false, has_envs = false, has_buffers = false,
         has_boss_type = false;
    int steps = 0, seed = 42, envs = 0, buffers = 0, boss_type = 50;
    const char *init_arg = "";
    const char *resume_state = "";
    const char *gpu_arg = NULL;
    const char *out_arg = "";
    const char *hp_schedule = "";

    for (int i = 0; i < argc; i++) {
        const char *val = NULL;
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            return print_subcommand_help("train");
        } else if (match_opt_val(argc, argv, &i, "--steps", &val)) {
            steps = parse_int_or_die("--steps", val);
            has_steps = true;
        } else if (match_opt_val(argc, argv, &i, "--init", &val)) {
            init_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--resume-state", &val)) {
            resume_state = val;
        } else if (match_opt_val(argc, argv, &i, "--gpu", &val)) {
            gpu_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--out", &val)) {
            out_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--seed", &val)) {
            seed = parse_int_or_die("--seed", val);
            has_seed = true;
        } else if (match_opt_val(argc, argv, &i, "--envs", &val)) {
            envs = parse_int_or_die("--envs", val);
            has_envs = true;
        } else if (match_opt_val(argc, argv, &i, "--buffers", &val)) {
            buffers = parse_int_or_die("--buffers", val);
            has_buffers = true;
        } else if (match_opt_val(argc, argv, &i, "--boss-type", &val)) {
            boss_type = parse_int_or_die("--boss-type", val);
            has_boss_type = true;
        } else if (match_opt_val(argc, argv, &i, "--hp-schedule", &val)) {
            hp_schedule = val;
        } else if (argv[i][0] != '-' && !config_arg) {
            config_arg = argv[i];
        } else {
            fprintf(stderr, "Error: unexpected argument for train: %s\n", argv[i]);
            return 2;
        }
    }

    if (!config_arg) {
        fprintf(stderr, "Error: train requires <config> (e.g. configs/prog_t0.cfg)\n");
        return 2;
    }

    char cfg_abs[PATH_MAX];
    if (!resolve_config_path(config_arg, cfg_abs, sizeof(cfg_abs))) {
        fprintf(stderr, "Error: config file not found: %s\n", config_arg);
        return 1;
    }

    RunConfigMeta meta;
    if (!parse_config_meta(cfg_abs, &meta)) return 1;

    char out_dir[PATH_MAX];
    if (out_arg[0] != '\0') {
        abs_path(out_arg, out_dir, sizeof(out_dir));
    } else {
        char stamp[64], rel_out[512];
        timestamp_str(stamp, sizeof(stamp));
        snprintf(rel_out, sizeof(rel_out), "out/train/%s-%s", meta.name, stamp);
        join_path(out_dir, sizeof(out_dir), g_repo_root, rel_out);
    }
    mkdir_p(out_dir);

    char device[64], nn_bin[PATH_MAX];
    apply_gpu_env(gpu_arg, device, sizeof(device));
    join_path(nn_bin, sizeof(nn_bin), g_repo_root, "out/csrc/nn");
    if (!is_exec(nn_bin)) {
        fprintf(stderr, "Error: %s not found; run 'make -j$(nproc) nn' first\n", nn_bin);
        return 1;
    }

    int eff_seed = has_seed ? seed : meta.seed;

    if (str_ieq(meta.mode, "boss")) {

        GauntletStage single_stage;
        GauntletStage *stages = NULL;
        int n_stages = 0;

        if (!has_boss_type && meta.gauntlet_count > 0) {
            stages = meta.gauntlet;
            n_stages = meta.gauntlet_count;
        } else {
            memset(&single_stage, 0, sizeof(single_stage));
            single_stage.boss_type = has_boss_type ? boss_type : meta.boss_type;
            copy_str(single_stage.name, sizeof(single_stage.name), meta.name);
            copy_str(single_stage.scenarios_file, sizeof(single_stage.scenarios_file),
                     meta.scenarios_file);
            copy_str(single_stage.holdout_file, sizeof(single_stage.holdout_file),
                     meta.holdout_file);
            stages = &single_stage;
            n_stages = 1;
        }

        char init_w[PATH_MAX] = {0};
        if (init_arg[0] != '\0') abs_path(init_arg, init_w, sizeof(init_w));

        for (int idx = 0; idx < n_stages; idx++) {
            GauntletStage *st = &stages[idx];
            char stage_out[PATH_MAX];
            if (n_stages == 1) {
                copy_str(stage_out, sizeof(stage_out), out_dir);
            } else {
                char sname[SMALL_BUF];
                if (st->name[0] != '\0') {
                    copy_str(sname, sizeof(sname), st->name);
                } else {
                    snprintf(sname, sizeof(sname), "boss_%d", st->boss_type);
                }
                char sub[320];
                snprintf(sub, sizeof(sub), "%02d_%s", idx, sname);
                join_path(stage_out, sizeof(stage_out), out_dir, sub);
            }
            mkdir_p(stage_out);

            char train_f[PATH_MAX] = {0}, holdout_f[PATH_MAX] = {0};
            if (st->scenarios_file[0] != '\0') {
                resolve_data_path(st->scenarios_file, train_f, sizeof(train_f));
            }
            if (st->holdout_file[0] != '\0') {
                resolve_data_path(st->holdout_file, holdout_f, sizeof(holdout_f));
            }

            ArgVec av;
            av_init(&av);
            av_push(&av, nn_bin);
            av_push(&av, "train-boss");
            av_push_kv(&av, "--config", cfg_abs);
            av_push_kv(&av, "--device", device);
            av_push_kv(&av, "--out-dir", stage_out);
            av_push_kv_int(&av, "--boss-type", st->boss_type);
            av_push_kv(&av, "--hp-schedule",
                       hp_schedule[0] != '\0' ? hp_schedule : meta.hp_schedule);
            av_push_kv(&av, "--ratchet-kill-rate", meta.ratchet_kill_rate);
            av_push_kv_int(&av, "--ratchet-window", meta.ratchet_window);
            av_push_kv_int(&av, "--eval-every-steps",
                           meta.has_eval_every_steps ? meta.eval_every_steps : 5000000);
            av_push_kv_int(&av, "--eval-episodes",
                           meta.has_eval_episodes ? meta.eval_episodes : 32);
            av_push_kv_int(&av, "--eval-num-envs",
                           meta.has_eval_num_envs ? meta.eval_num_envs : 16);
            av_push_kv_int(&av, "--seed", eff_seed);
            if (has_steps) av_push_kv_int(&av, "--total-timesteps", steps);
            if (train_f[0] != '\0') av_push_kv(&av, "--train-file", train_f);
            if (holdout_f[0] != '\0') av_push_kv(&av, "--holdout-file", holdout_f);
            if (init_w[0] != '\0') av_push_kv(&av, "--init-weights", init_w);
            if (has_envs) av_push_kv_int(&av, "--num-envs", envs);
            if (has_buffers) av_push_kv_int(&av, "--buffers", buffers);

            if (idx == n_stages - 1) {
                int rc = exec_cmd(&av, g_repo_root);
                av_free(&av);
                return rc;
            }
            int rc = run_cmd(&av, g_repo_root);
            av_free(&av);
            if (rc != 0) return rc;

            char best_ckpt[PATH_MAX];
            if (join_path(best_ckpt, sizeof(best_ckpt), stage_out, "best_holdout.bin") &&
                is_file(best_ckpt)) {
                copy_str(init_w, sizeof(init_w), best_ckpt);
            }
        }
        return 0;
    }

    /* Progression RL + Go-Explore (env_mode=1) */
    ArgVec av;
    av_init(&av);
    av_push(&av, nn_bin);
    av_push(&av, "train-prog");
    av_push_kv(&av, "--config", cfg_abs);
    av_push_kv(&av, "--device", device);
    av_push_kv(&av, "--out-dir", out_dir);
    av_push_kv_int(&av, "--eval-every-steps",
                   meta.has_eval_every_steps ? meta.eval_every_steps : 2000000);
    av_push_kv_int(&av, "--eval-episodes",
                   meta.has_eval_episodes ? meta.eval_episodes : 32);
    av_push_kv_int(&av, "--eval-num-envs",
                   meta.has_eval_num_envs ? meta.eval_num_envs : 8);
    av_push_kv_int(&av, "--seed", eff_seed);
    if (has_steps) av_push_kv_int(&av, "--total-timesteps", steps);
    if (init_arg[0] != '\0') {
        char init_abs[PATH_MAX];
        abs_path(init_arg, init_abs, sizeof(init_abs));
        av_push_kv(&av, "--init-weights", init_abs);
    }
    if (resume_state[0] != '\0') {
        char rs_abs[PATH_MAX];
        abs_path(resume_state, rs_abs, sizeof(rs_abs));
        av_push_kv(&av, "--resume-state", rs_abs);
    }
    if (has_envs) av_push_kv_int(&av, "--num-envs", envs);
    if (has_buffers) av_push_kv_int(&av, "--buffers", buffers);
    if (meta.scenarios_file[0] != '\0') {
        char train_f[PATH_MAX];
        resolve_data_path(meta.scenarios_file, train_f, sizeof(train_f));
        av_push_kv(&av, "--train-file", train_f);
    }
    if (meta.holdout_file[0] != '\0') {
        char hold_f[PATH_MAX];
        resolve_data_path(meta.holdout_file, hold_f, sizeof(hold_f));
        av_push_kv(&av, "--holdout-file", hold_f);
    }
    if (meta.has_goexplore_p_end) {
        av_push_kv(&av, "--goexplore-p-end", meta.goexplore_p_end);
    }
    if (meta.goexplore_anneal_steps[0] != '\0') {
        av_push_kv(&av, "--goexplore-anneal-steps", meta.goexplore_anneal_steps);
    }

    int rc = exec_cmd(&av, g_repo_root);
    av_free(&av);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: eval (dispatches to csrc/nn/scripts/eval_full_fidelity.py)     */
/* -------------------------------------------------------------------------- */

static int cmd_eval(int argc, char **argv) {
    const char *config_arg = NULL;
    const char *weights_arg = NULL;
    bool has_episodes = false, has_client = false, has_max_steps = false,
         has_num_envs = false, has_boss_type = false;
    int episodes = 32, zero_obs = 0, client = 1, max_steps = 4500, num_envs = 8,
        seed = 42, boss_type = 50;
    const char *record_best = "";
    const char *gpu_arg = NULL;
    const char *scenario_arg = "";
    const char *scenarios_file_arg = "";
    const char *json_out = "";

    for (int i = 0; i < argc; i++) {
        const char *val = NULL;
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            return print_subcommand_help("eval");
        } else if (match_opt_val(argc, argv, &i, "--episodes", &val)) {
            episodes = parse_int_or_die("--episodes", val);
            has_episodes = true;
        } else if (strcmp(argv[i], "--zero-obs") == 0) {
            if (i + 1 < argc && (strcmp(argv[i + 1], "0") == 0 || strcmp(argv[i + 1], "1") == 0)) {
                zero_obs = atoi(argv[++i]);
            } else {
                zero_obs = 1;
            }
        } else if (starts_with(argv[i], "--zero-obs=")) {
            zero_obs = parse_int_or_die("--zero-obs", argv[i] + 11);
            if (zero_obs != 0 && zero_obs != 1) {
                fprintf(stderr, "Error: --zero-obs must be 0 or 1\n");
                return 2;
            }
        } else if (match_opt_val(argc, argv, &i, "--client", &val)) {
            client = parse_int_or_die("--client", val);
            if (client != 0 && client != 1) {
                fprintf(stderr, "Error: --client must be 0 or 1\n");
                return 2;
            }
            has_client = true;
        } else if (match_opt_val(argc, argv, &i, "--max-steps", &val)) {
            max_steps = parse_int_or_die("--max-steps", val);
            has_max_steps = true;
        } else if (match_opt_val(argc, argv, &i, "--record-best", &val)) {
            record_best = val;
        } else if (match_opt_val(argc, argv, &i, "--gpu", &val)) {
            gpu_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--num-envs", &val)) {
            num_envs = parse_int_or_die("--num-envs", val);
            has_num_envs = true;
        } else if (match_opt_val(argc, argv, &i, "--seed", &val)) {
            seed = parse_int_or_die("--seed", val);
        } else if (match_opt_val(argc, argv, &i, "--boss-type", &val)) {
            boss_type = parse_int_or_die("--boss-type", val);
            has_boss_type = true;
        } else if (match_opt_val(argc, argv, &i, "--scenario", &val)) {
            scenario_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--scenarios-file", &val)) {
            scenarios_file_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--json-out", &val)) {
            json_out = val;
        } else if (argv[i][0] != '-') {
            if (!config_arg) config_arg = argv[i];
            else if (!weights_arg) weights_arg = argv[i];
            else {
                fprintf(stderr, "Error: unexpected positional argument for eval: %s\n", argv[i]);
                return 2;
            }
        } else {
            fprintf(stderr, "Error: unknown option for eval: %s\n", argv[i]);
            return 2;
        }
    }

    if (!config_arg || !weights_arg) {
        fprintf(stderr, "Error: eval requires <config> <weights>\n");
        return 2;
    }

    char cfg_abs[PATH_MAX], weights_abs[PATH_MAX];
    if (!resolve_config_path(config_arg, cfg_abs, sizeof(cfg_abs))) {
        fprintf(stderr, "Error: config file not found: %s\n", config_arg);
        return 1;
    }
    abs_path(weights_arg, weights_abs, sizeof(weights_abs));

    RunConfigMeta meta;
    if (!parse_config_meta(cfg_abs, &meta)) return 1;

    int eff_episodes = has_episodes ? episodes : (meta.has_eval_episodes ? meta.eval_episodes : 32);
    int def_client = (meta.env_mode == 1 || meta.env_mode == 2) ? 1 : 0;
    int eff_client = has_client ? client : (meta.has_eval_client ? meta.eval_client : def_client);
    int eff_max_steps = has_max_steps
                            ? max_steps
                            : (meta.has_eval_max_steps ? meta.eval_max_steps : meta.env_max_steps);
    int req_envs = has_num_envs ? num_envs : (meta.has_eval_num_envs ? meta.eval_num_envs : 8);
    int eff_envs = req_envs < eff_episodes ? req_envs : eff_episodes;
    if (eff_envs < 1) eff_envs = 1;
    int req_bufs = meta.has_eval_num_buffers ? meta.eval_num_buffers : 2;
    int eff_bufs = req_bufs < eff_envs ? req_bufs : eff_envs;
    if (eff_bufs < 1) eff_bufs = 1;
    while (eff_bufs > 1 && (eff_envs % eff_bufs) != 0) eff_bufs--;

    char device[64], nn_bin[PATH_MAX];
    apply_gpu_env(gpu_arg, device, sizeof(device));
    join_path(nn_bin, sizeof(nn_bin), g_repo_root, "out/csrc/nn");
    if (!is_exec(nn_bin)) {
        fprintf(stderr, "Error: %s not found; run 'make -j$(nproc) nn' first\n", nn_bin);
        return 1;
    }

    ArgVec av;
    av_init(&av);
    av_push(&av, nn_bin);
    av_push(&av, "eval");
    av_push_kv(&av, "--config", cfg_abs);
    av_push_kv(&av, "--checkpoint", weights_abs);
    av_push_kv_int(&av, "--env-mode", meta.env_mode);
    av_push_kv_int(&av, "--client", eff_client);
    av_push_kv_int(&av, "--episodes", eff_episodes);
    av_push_kv_int(&av, "--num-envs", eff_envs);
    av_push_kv_int(&av, "--num-buffers", eff_bufs);
    av_push_kv_int(&av, "--max-steps", eff_max_steps);
    av_push_kv_int(&av, "--zero-obs", zero_obs);
    av_push_kv(&av, "--device", device);
    av_push_kv_int(&av, "--seed", seed);

    if (meta.env_mode == 2) {
        av_push_kv_int(&av, "--boss-type", has_boss_type ? boss_type : meta.boss_type);
    }
    if (scenario_arg[0] != '\0') {
        char p[PATH_MAX];
        resolve_data_path(scenario_arg, p, sizeof(p));
        av_push_kv(&av, "--scenario", p);
    } else if (scenarios_file_arg[0] != '\0') {
        char p[PATH_MAX];
        resolve_data_path(scenarios_file_arg, p, sizeof(p));
        av_push_kv(&av, "--scenarios-file", p);
    } else if (meta.holdout_file[0] != '\0') {
        char p[PATH_MAX];
        resolve_data_path(meta.holdout_file, p, sizeof(p));
        av_push_kv(&av, "--scenarios-file", p);
    }
    if (record_best[0] != '\0') {
        char p[PATH_MAX];
        abs_path(record_best, p, sizeof(p));
        av_push_kv(&av, "--record-best-trace", p);
    }
    if (json_out[0] != '\0') {
        char p[PATH_MAX];
        abs_path(json_out, p, sizeof(p));
        av_push_kv(&av, "--json-out", p);
    }

    int rc = exec_cmd(&av, g_repo_root);
    av_free(&av);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: bc (dispatches to csrc/nn/scripts/bc.py)                       */
/* -------------------------------------------------------------------------- */

static int cmd_bc(int argc, char **argv) {
    const char *config_arg = NULL;
    const char *data_arg = "";
    const char *out_arg = "";
    const char *epochs_arg = "20";
    const char *lr_arg = "0.001";
    const char *init_arg = "";
    const char *gpu_arg = NULL;
    const char *json_out = "";

    for (int i = 0; i < argc; i++) {
        const char *val = NULL;
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            return print_subcommand_help("bc");
        } else if (match_opt_val(argc, argv, &i, "--data", &val)) {
            data_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--out", &val)) {
            out_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--epochs", &val)) {
            (void)parse_int_or_die("--epochs", val);
            epochs_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--lr", &val)) {
            lr_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--init", &val)) {
            init_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--gpu", &val)) {
            gpu_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--json-out", &val)) {
            json_out = val;
        } else if (argv[i][0] != '-' && !config_arg) {
            config_arg = argv[i];
        } else {
            fprintf(stderr, "Error: unexpected argument for bc: %s\n", argv[i]);
            return 2;
        }
    }

    if (!config_arg || data_arg[0] == '\0' || out_arg[0] == '\0') {
        fprintf(stderr, "Error: bc requires <config> --data FILE.lbc --out WEIGHTS.bin\n");
        return 2;
    }

    char cfg_abs[PATH_MAX], data_abs[PATH_MAX], out_abs[PATH_MAX];
    if (!resolve_config_path(config_arg, cfg_abs, sizeof(cfg_abs))) {
        fprintf(stderr, "Error: config file not found: %s\n", config_arg);
        return 1;
    }
    resolve_data_path(data_arg, data_abs, sizeof(data_abs));
    abs_path(out_arg, out_abs, sizeof(out_abs));

    char device[64], nn_bin[PATH_MAX];
    apply_gpu_env(gpu_arg, device, sizeof(device));
    join_path(nn_bin, sizeof(nn_bin), g_repo_root, "out/csrc/nn");
    if (!is_exec(nn_bin)) {
        fprintf(stderr, "Error: %s not found; run 'make -j$(nproc) nn' first\n", nn_bin);
        return 1;
    }

    ArgVec av;
    av_init(&av);
    av_push(&av, nn_bin);
    av_push(&av, "bc");
    av_push_kv(&av, "--config", cfg_abs);
    av_push_kv(&av, "--data", data_abs);
    av_push_kv(&av, "--out", out_abs);
    av_push_kv(&av, "--epochs", epochs_arg);
    av_push_kv(&av, "--lr", lr_arg);
    av_push_kv(&av, "--device", device);
    if (init_arg[0] != '\0') {
        char p[PATH_MAX];
        abs_path(init_arg, p, sizeof(p));
        av_push_kv(&av, "--init", p);
    }
    if (json_out[0] != '\0') {
        char p[PATH_MAX];
        abs_path(json_out, p, sizeof(p));
        av_push_kv(&av, "--json-out", p);
    }

    int rc = exec_cmd(&av, g_repo_root);
    av_free(&av);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: render (ZERO Python)                                           */
/* -------------------------------------------------------------------------- */

static int cmd_render(int argc, char **argv) {
    const char *src_arg = NULL;
    const char *out_arg = "";
    int width = 960;
    int height = 540;
    bool sfx = false;
    bool xray = false;
    const char *atlas_arg = "";
    bool has_ticks = false;
    int ticks = 0;
    const char *label = "";

    for (int i = 0; i < argc; i++) {
        const char *val = NULL;
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            return print_subcommand_help("render");
        } else if (match_opt_val(argc, argv, &i, "--out", &val)) {
            out_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--width", &val)) {
            width = parse_int_or_die("--width", val);
        } else if (match_opt_val(argc, argv, &i, "--height", &val)) {
            height = parse_int_or_die("--height", val);
        } else if (strcmp(argv[i], "--sfx") == 0) {
            sfx = true;
        } else if (strcmp(argv[i], "--xray") == 0) {
            xray = true;
        } else if (match_opt_val(argc, argv, &i, "--atlas", &val)) {
            atlas_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--ticks", &val)) {
            ticks = parse_int_or_die("--ticks", val);
            has_ticks = true;
        } else if (match_opt_val(argc, argv, &i, "--label", &val)) {
            label = val;
        } else if (argv[i][0] != '-' && !src_arg) {
            src_arg = argv[i];
        } else {
            fprintf(stderr, "Error: unexpected argument for render: %s\n", argv[i]);
            return 2;
        }
    }

    if (!src_arg || out_arg[0] == '\0') {
        fprintf(stderr, "Error: render requires <trace_or_run> --out FILE\n");
        return 2;
    }

    char src_abs[PATH_MAX], out_abs[PATH_MAX], out_dir[PATH_MAX];
    abs_path(src_arg, src_abs, sizeof(src_abs));
    abs_path(out_arg, out_abs, sizeof(out_abs));
    parent_dir(out_abs, out_dir, sizeof(out_dir));
    mkdir_p(out_dir);

    char atlas[PATH_MAX];
    find_atlas(atlas_arg, atlas, sizeof(atlas));

    char renderer[PATH_MAX];
    join_path(renderer, sizeof(renderer), g_repo_root, "out/csrc/terraria_render");
    if (is_exec(renderer)) {
        bool src_is_dir = is_dir(src_abs);
        if (sfx) {
            fprintf(stderr,
                    "[luminite] warning: --sfx requested; rendering native video without Python SFX mixer\n");
        }
        ArgVec av;
        av_init(&av);
        av_push(&av, renderer);
        av_push_kv(&av, "--mode", src_is_dir ? "golden" : "trace");
        av_push_kv(&av, src_is_dir ? "--run" : "--trace", src_abs);
        av_push_kv(&av, "--out", out_abs);
        av_push_kv_int(&av, "--width", width);
        av_push_kv_int(&av, "--height", height);
        av_push_kv(&av, "--xray", xray ? "1" : "0");
        if (atlas[0] != '\0') av_push_kv(&av, "--atlas", atlas);
        if (has_ticks) av_push_kv_int(&av, "--ticks", ticks);
        if (label[0] != '\0') av_push_kv(&av, "--label", label);

        int rc = exec_cmd(&av, g_repo_root);
        av_free(&av);
        return rc;
    }

    /* Fall back to native headless luminite_viewer */
    char viewer[PATH_MAX];
    join_path(viewer, sizeof(viewer), g_repo_root, "out/csrc/luminite_viewer");
    if (!is_exec(viewer)) {
        char jobs_num[32], jobs_flag[48], csrc_dir[PATH_MAX], town_path[PATH_MAX];
        nproc_str(jobs_num, sizeof(jobs_num));
        snprintf(jobs_flag, sizeof(jobs_flag), "-j%s", jobs_num);
        join_path(csrc_dir, sizeof(csrc_dir), g_repo_root, "csrc");
        find_town_json("", town_path, sizeof(town_path));
        if (town_path[0] != '\0') setenv("TOWN_NAMES_JSON", town_path, 0);

        ArgVec build;
        av_init(&build);
        av_push(&build, "make");
        av_push(&build, jobs_flag);
        av_push_kv(&build, "-C", csrc_dir);
        av_push(&build, "viewer");
        int rc = run_cmd(&build, g_repo_root);
        av_free(&build);
        if (rc != 0 || !is_exec(viewer)) {
            fprintf(stderr, "Error: %s not built. Run `out/bin/luminite setup`.\n", viewer);
            return 1;
        }
    }

    ArgVec av;
    av_init(&av);
    av_push(&av, viewer);
    av_push_kv(&av, "--scenario", src_abs);
    av_push_kv(&av, "--dump-png", out_abs);
    av_push_kv_int(&av, "--width", width);
    av_push_kv_int(&av, "--height", height);
    if (atlas[0] != '\0') av_push_kv(&av, "--atlas", atlas);

    int rc = exec_cmd(&av, g_repo_root);
    av_free(&av);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: play (ZERO Python)                                             */
/* -------------------------------------------------------------------------- */

static int cmd_play(int argc, char **argv) {
    const char *scenario_arg = "";
    bool has_seed = false;
    int seed = 0;
    ArgVec extra;
    av_init(&extra);

    for (int i = 0; i < argc; i++) {
        const char *val = NULL;
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            av_free(&extra);
            return print_subcommand_help("play");
        } else if (match_opt_val(argc, argv, &i, "--scenario", &val)) {
            scenario_arg = val;
        } else if (match_opt_val(argc, argv, &i, "--seed", &val)) {
            seed = parse_int_or_die("--seed", val);
            has_seed = true;
        } else {
            av_push(&extra, argv[i]);
        }
    }

    char bin_path[PATH_MAX];
    join_path(bin_path, sizeof(bin_path), g_repo_root, "out/csrc/luminite_viewer");
    if (!is_exec(bin_path)) {
        char jobs_num[32], jobs_flag[48], csrc_dir[PATH_MAX], town_path[PATH_MAX];
        nproc_str(jobs_num, sizeof(jobs_num));
        snprintf(jobs_flag, sizeof(jobs_flag), "-j%s", jobs_num);
        join_path(csrc_dir, sizeof(csrc_dir), g_repo_root, "csrc");
        find_town_json("", town_path, sizeof(town_path));
        if (town_path[0] != '\0') setenv("TOWN_NAMES_JSON", town_path, 0);

        ArgVec build;
        av_init(&build);
        av_push(&build, "make");
        av_push(&build, jobs_flag);
        av_push_kv(&build, "-C", csrc_dir);
        av_push(&build, "viewer");
        av_push(&build, "WITH_SDL=1");
        av_push(&build, "WITH_UI=1");
        av_push(&build, "WITH_F3=1");
        int rc = run_cmd(&build, g_repo_root);
        av_free(&build);
        if (rc != 0 || !is_exec(bin_path)) {
            fprintf(stderr,
                    "Error: %s not built. Run `make viewer WITH_SDL=1 WITH_UI=1 WITH_F3=1`.\n",
                    bin_path);
            av_free(&extra);
            return 1;
        }
    }

    bool extra_has_scen = false;
    bool extra_has_atlas = false;
    for (int i = 0; i < extra.count; i++) {
        if (strcmp(extra.items[i], "--scenario") == 0 ||
            starts_with(extra.items[i], "--scenario=")) {
            extra_has_scen = true;
        }
        if (strcmp(extra.items[i], "--atlas") == 0 ||
            starts_with(extra.items[i], "--atlas=")) {
            extra_has_atlas = true;
        }
    }

    ArgVec av;
    av_init(&av);
    av_push(&av, bin_path);
    if (scenario_arg[0] != '\0') {
        char resolved[PATH_MAX];
        resolve_data_path(scenario_arg, resolved, sizeof(resolved));
        av_push_kv(&av, "--scenario", resolved);
    } else if (!extra_has_scen) {
        char def_scen[PATH_MAX];
        default_scenario(def_scen, sizeof(def_scen));
        if (def_scen[0] != '\0') av_push_kv(&av, "--scenario", def_scen);
    }
    if (!extra_has_atlas) {
        char atlas[PATH_MAX];
        find_atlas("", atlas, sizeof(atlas));
        if (atlas[0] != '\0') av_push_kv(&av, "--atlas", atlas);
    }
    if (has_seed) av_push_kv_int(&av, "--seed", seed);
    for (int i = 0; i < extra.count; i++) {
        av_push(&av, extra.items[i]);
    }
    av_free(&extra);

    int rc = exec_cmd(&av, g_repo_root);
    av_free(&av);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Subcommands: batch-render and puffer (ZERO Python)                         */
/* -------------------------------------------------------------------------- */

static int ensure_batch_render_bin(char *bin_path, size_t bin_sz) {
    join_path(bin_path, bin_sz, g_repo_root, "out/csrc/luminite_batch_render");
    if (is_exec(bin_path)) return 0;

    char jobs_num[32], jobs_flag[48], csrc_dir[PATH_MAX], town_path[PATH_MAX];
    nproc_str(jobs_num, sizeof(jobs_num));
    snprintf(jobs_flag, sizeof(jobs_flag), "-j%s", jobs_num);
    join_path(csrc_dir, sizeof(csrc_dir), g_repo_root, "csrc");
    find_town_json("", town_path, sizeof(town_path));
    if (town_path[0] != '\0') setenv("TOWN_NAMES_JSON", town_path, 0);

    ArgVec build;
    av_init(&build);
    av_push(&build, "make");
    av_push(&build, jobs_flag);
    av_push_kv(&build, "-C", csrc_dir);
    av_push(&build, "batch-render");
    int rc = run_cmd(&build, g_repo_root);
    av_free(&build);
    if (rc != 0 || !is_exec(bin_path)) {
        fprintf(stderr, "Error: %s not built. Run `make batch-render`.\n", bin_path);
        return 1;
    }
    return 0;
}

static void append_default_scenarios(ArgVec *av, bool has_scen, bool has_scens) {
    if (has_scen || has_scens) return;
    char p[PATH_MAX];
    join_path(p, sizeof(p), g_repo_root, "out/worldbank/train_10a.txt");
    if (is_file(p)) {
        av_push_kv(av, "--scenarios", p);
        return;
    }
    join_path(p, sizeof(p), g_repo_root, "out/worldbank/train.txt");
    if (is_file(p)) {
        av_push_kv(av, "--scenarios", p);
        return;
    }
    default_scenario(p, sizeof(p));
    if (p[0] != '\0') av_push_kv(av, "--scenario", p);
}

static int cmd_batch_render(int argc, char **argv) {
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            return print_subcommand_help("batch-render");
        }
    }
    char bin_path[PATH_MAX];
    if (ensure_batch_render_bin(bin_path, sizeof(bin_path)) != 0) return 1;

    bool has_atlas = false, has_scen = false, has_scens = false;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--atlas") == 0) has_atlas = true;
        else if (strcmp(argv[i], "--scenario") == 0) has_scen = true;
        else if (strcmp(argv[i], "--scenarios") == 0) has_scens = true;
    }

    ArgVec av;
    av_init(&av);
    av_push(&av, bin_path);
    append_default_scenarios(&av, has_scen, has_scens);
    if (!has_atlas) {
        char atlas[PATH_MAX];
        find_atlas("", atlas, sizeof(atlas));
        if (atlas[0] != '\0') av_push_kv(&av, "--atlas", atlas);
    }
    for (int i = 0; i < argc; i++) av_push(&av, argv[i]);

    int rc = exec_cmd(&av, g_repo_root);
    av_free(&av);
    return rc;
}

static int cmd_puffer(int argc, char **argv) {
    if (argc < 1 || strcmp(argv[0], "-h") == 0 || strcmp(argv[0], "--help") == 0) {
        return print_subcommand_help("puffer");
    }
    const char *sub = argv[0];
    if (strcmp(sub, "bench") == 0) {
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
                return print_subcommand_help("puffer");
            }
        }
        char bin_path[PATH_MAX];
        if (ensure_batch_render_bin(bin_path, sizeof(bin_path)) != 0) return 1;
        bool has_scen = false, has_scens = false;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--scenario") == 0) has_scen = true;
            else if (strcmp(argv[i], "--scenarios") == 0) has_scens = true;
        }
        ArgVec av;
        av_init(&av);
        av_push(&av, bin_path);
        av_push(&av, "--puffer-bench");
        append_default_scenarios(&av, has_scen, has_scens);
        for (int i = 1; i < argc; i++) av_push(&av, argv[i]);
        int rc = exec_cmd(&av, g_repo_root);
        av_free(&av);
        return rc;
    }
    if (strcmp(sub, "train") == 0 || strcmp(sub, "eval") == 0) {
        char cfg_path[PATH_MAX];
        join_path(cfg_path, sizeof(cfg_path), g_repo_root, "configs/puffer.cfg");
        if (argc > MAX_ARGS - 2) {
            fprintf(stderr, "Error: too many arguments for puffer %s\n", sub);
            return 2;
        }
        char *fwd[MAX_ARGS];
        fwd[0] = cfg_path;
        for (int i = 1; i < argc; i++) fwd[i] = argv[i];
        if (strcmp(sub, "train") == 0) return cmd_train(argc, fwd);
        return cmd_eval(argc, fwd);
    }
    fprintf(stderr, "Error: unknown puffer action '%s' (expected bench, train, or eval)\n", sub);
    return 2;
}

/* -------------------------------------------------------------------------- */
/* Entry point                                                                */
/* -------------------------------------------------------------------------- */

int main(int argc, char **argv) {
    init_repo_root(argc > 0 ? argv[0] : NULL);

    if (argc < 2 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        print_help(stdout);
        return 0;
    }

    const char *cmd = argv[1];
    if (strcmp(cmd, "help") == 0) {
        if (argc > 2) return print_subcommand_help(argv[2]);
        print_help(stdout);
        return 0;
    }
    if (strcmp(cmd, "setup") == 0) return cmd_setup(argc - 2, argv + 2);
    if (strcmp(cmd, "gate") == 0) return cmd_gate(argc - 2, argv + 2);
    if (strcmp(cmd, "profile") == 0) return cmd_profile(argc - 2, argv + 2);
    if (strcmp(cmd, "train") == 0) return cmd_train(argc - 2, argv + 2);
    if (strcmp(cmd, "eval") == 0) return cmd_eval(argc - 2, argv + 2);
    if (strcmp(cmd, "bc") == 0) return cmd_bc(argc - 2, argv + 2);
    if (strcmp(cmd, "render") == 0) return cmd_render(argc - 2, argv + 2);
    if (strcmp(cmd, "batch-render") == 0) return cmd_batch_render(argc - 2, argv + 2);
    if (strcmp(cmd, "puffer") == 0) return cmd_puffer(argc - 2, argv + 2);
    if (strcmp(cmd, "play") == 0) return cmd_play(argc - 2, argv + 2);

    fprintf(stderr, "Error: unknown command '%s'\n\n", cmd);
    print_help(stderr);
    return 2;
}
