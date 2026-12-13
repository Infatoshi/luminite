// luminite_nn.cu - Standalone native C++/CUDA trainer, evaluator, BC, and DAgger runner.
// Zero Python, zero pybind11, zero numpy. Directly replaces bindings.cu + csrc/nn/*.py.

#ifdef ENV_BINDING_SRC
#include ENV_BINDING_SRC
#endif

#include <string>
#include <vector>
#include "pufferlib.cu"
#include "nn_config.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace lnn;

static std::string g_self_exe;
static std::string g_repo_root;

static const char* kMilestoneNames[20] = {
    "wood_1", "wood_10", "craft_bench", "place_bench", "stone_20", "mine_ore", "craft_torch",
    "craft_furnace", "craft_sword", "kill_hostile", "place_furnace", "metal_bar", "craft_anvil",
    "place_anvil", "metal_pick", "craft_bow", "armor_piece", "life_crystal", "boss_summon", "kill_boss"
};

static const char* kBossKeys[5] = {
    "boss_kill", "boss_hp_frac", "boss_dmg", "grapple_uses", "heal_uses"
};

// ============================================================================
// Core PuffeRL native helpers (weights, PST1 state, rollouts, log)
// ============================================================================

struct PufStateHeader {
    char magic[4];             // "PST1"
    uint32_t version;          // 1
    uint64_t wb_bytes;         // numel(master_weights) * 4
    uint64_t ref_bytes;        // numel(ref_param_puf) * precision_bytes, 0 if !has_ref
    uint32_t has_ref;
    uint32_t precision_bytes;  // sizeof(precision_t)
    int64_t epoch;
    int64_t global_step;
};
static_assert(sizeof(PufStateHeader) == 48, "PufStateHeader layout changed");

struct StateLoadInfo {
    int64_t epoch = 0;
    int64_t global_step = 0;
    bool has_ref = false;
    bool ref_restored = false;
    int64_t bytes = 0;
};

static void native_save_weights(PuffeRL& pufferl, const std::string& path) {
    int64_t nbytes = (int64_t)numel(pufferl.master_weights.shape) * (int64_t)sizeof(float);
    std::vector<char> buf((size_t)nbytes);
    cudaMemcpy(buf.data(), pufferl.master_weights.data, (size_t)nbytes, cudaMemcpyDeviceToHost);
    mkdir_p(dirname_of(path));
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) throw std::runtime_error("Failed to open " + path + " for writing");
    if ((int64_t)fwrite(buf.data(), 1, (size_t)nbytes, f) != nbytes) {
        fclose(f);
        throw std::runtime_error("Short write to " + path);
    }
    fclose(f);
}

static void native_load_weights(PuffeRL& pufferl, const std::string& path) {
    int64_t nbytes = (int64_t)numel(pufferl.master_weights.shape) * (int64_t)sizeof(float);
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("Failed to open " + path + " for reading");
    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (file_size != nbytes) {
        fclose(f);
        throw std::runtime_error("Weight file size mismatch: expected " +
                                 std::to_string(nbytes) + " bytes, got " + std::to_string(file_size));
    }
    std::vector<char> buf((size_t)nbytes);
    if ((int64_t)fread(buf.data(), 1, (size_t)nbytes, f) != nbytes) {
        fclose(f);
        throw std::runtime_error("Failed to read weight file: " + path);
    }
    fclose(f);
    cudaMemcpy(pufferl.master_weights.data, buf.data(), (size_t)nbytes, cudaMemcpyHostToDevice);
    if (USE_BF16) {
        int n = numel(pufferl.param_puf.shape);
        cast<<<grid_size(n), BLOCK_SIZE, 0, pufferl.default_stream>>>(
            pufferl.param_puf.data, pufferl.master_weights.data, n);
    }
}

static void state_fwrite(FILE* f, const void* p, size_t n, const std::string& path) {
    if (fwrite(p, 1, n, f) != n) {
        fclose(f);
        throw std::runtime_error("save_state: short write to " + path);
    }
}

static void state_fread(FILE* f, void* p, size_t n, const std::string& path) {
    if (fread(p, 1, n, f) != n) {
        fclose(f);
        throw std::runtime_error("load_state: truncated state file " + path);
    }
}

static void native_save_state(PuffeRL& pufferl, const std::string& path) {
    cudaDeviceSynchronize();
    uint64_t wb_bytes = (uint64_t)numel(pufferl.master_weights.shape) * sizeof(float);
    bool has_ref = pufferl.ref_kl_enabled && pufferl.ref_param_puf.data != nullptr;
    uint64_t ref_bytes = has_ref ? (uint64_t)numel(pufferl.ref_param_puf.shape) * sizeof(precision_t) : 0;
    PufStateHeader h = {};
    memcpy(h.magic, "PST1", 4);
    h.version = 1;
    h.wb_bytes = wb_bytes;
    h.ref_bytes = ref_bytes;
    h.has_ref = has_ref ? 1u : 0u;
    h.precision_bytes = (uint32_t)sizeof(precision_t);
    h.epoch = (int64_t)pufferl.epoch;
    h.global_step = (int64_t)pufferl.global_step;

    std::vector<char> buf((size_t)std::max(wb_bytes, ref_bytes));
    mkdir_p(dirname_of(path));
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) throw std::runtime_error("Failed to open " + tmp + " for writing");
    state_fwrite(f, &h, sizeof(h), tmp);
    cudaMemcpy(buf.data(), pufferl.master_weights.data, (size_t)wb_bytes, cudaMemcpyDeviceToHost);
    state_fwrite(f, buf.data(), (size_t)wb_bytes, tmp);
    cudaMemcpy(buf.data(), pufferl.muon.mb_puf.data, (size_t)wb_bytes, cudaMemcpyDeviceToHost);
    state_fwrite(f, buf.data(), (size_t)wb_bytes, tmp);
    if (has_ref) {
        cudaMemcpy(buf.data(), pufferl.ref_param_puf.data, (size_t)ref_bytes, cudaMemcpyDeviceToHost);
        state_fwrite(f, buf.data(), (size_t)ref_bytes, tmp);
    }
    if (fclose(f) != 0) throw std::runtime_error("save_state: fclose failed for " + tmp);
    if (rename(tmp.c_str(), path.c_str()) != 0) {
        throw std::runtime_error("save_state: rename failed for " + path);
    }
}

static StateLoadInfo native_load_state(PuffeRL& pufferl, const std::string& path) {
    uint64_t wb_bytes = (uint64_t)numel(pufferl.master_weights.shape) * sizeof(float);
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("Failed to open " + path + " for reading");
    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    PufStateHeader h = {};
    if (file_size < (long)sizeof(h)) {
        fclose(f);
        throw std::runtime_error("load_state: truncated header in " + path);
    }
    state_fread(f, &h, sizeof(h), path);
    if (memcmp(h.magic, "PST1", 4) != 0 || h.version != 1 || h.wb_bytes != wb_bytes) {
        fclose(f);
        throw std::runtime_error("load_state: header/size mismatch in " + path);
    }
    uint64_t expect = sizeof(h) + 2 * h.wb_bytes + (h.has_ref ? h.ref_bytes : 0);
    if ((uint64_t)file_size != expect) {
        fclose(f);
        throw std::runtime_error("load_state: file size mismatch in " + path);
    }
    bool can_ref = pufferl.ref_kl_enabled && pufferl.ref_param_puf.data != nullptr;
    uint64_t my_ref_bytes = can_ref ? (uint64_t)numel(pufferl.ref_param_puf.shape) * sizeof(precision_t) : 0;
    if (h.has_ref && can_ref && (h.ref_bytes != my_ref_bytes || h.precision_bytes != sizeof(precision_t))) {
        fclose(f);
        throw std::runtime_error("load_state: ref_weights mismatch in " + path);
    }

    std::vector<char> master((size_t)wb_bytes), mom((size_t)wb_bytes), ref;
    state_fread(f, master.data(), (size_t)wb_bytes, path);
    state_fread(f, mom.data(), (size_t)wb_bytes, path);
    bool ref_restored = false;
    if (h.has_ref && can_ref) {
        ref.resize((size_t)h.ref_bytes);
        state_fread(f, ref.data(), (size_t)h.ref_bytes, path);
        ref_restored = true;
    }
    fclose(f);

    cudaDeviceSynchronize();
    cudaMemcpy(pufferl.master_weights.data, master.data(), (size_t)wb_bytes, cudaMemcpyHostToDevice);
    if (USE_BF16) {
        int n = numel(pufferl.param_puf.shape);
        cast<<<grid_size(n), BLOCK_SIZE, 0, pufferl.default_stream>>>(
            pufferl.param_puf.data, pufferl.master_weights.data, n);
    }
    cudaMemcpy(pufferl.muon.mb_puf.data, mom.data(), (size_t)wb_bytes, cudaMemcpyHostToDevice);
    if (ref_restored) {
        cudaMemcpy(pufferl.ref_param_puf.data, ref.data(), (size_t)h.ref_bytes, cudaMemcpyHostToDevice);
    }
    cudaDeviceSynchronize();

    fprintf(stderr, "[luminite_nn] load_state %s: restored (%llu B, ref=%s, saved_epoch=%lld, saved_step=%lld)\n",
            path.c_str(), (unsigned long long)wb_bytes, ref_restored ? "yes" : "no",
            (long long)h.epoch, (long long)h.global_step);

    StateLoadInfo info;
    info.epoch = h.epoch;
    info.global_step = h.global_step;
    info.has_ref = (h.has_ref != 0);
    info.ref_restored = ref_restored;
    info.bytes = file_size;
    return info;
}

static void native_rollouts(PuffeRL& pufferl) {
    double t0 = wall_clock();
    if (pufferl.hypers.reset_state && !pufferl.hypers.carry_state) {
        for (int i = 0; i < pufferl.hypers.num_buffers; i++) {
            puf_zero(&pufferl.buffer_states[i], pufferl.default_stream);
        }
        for (int b = 0; b < pufferl.num_frozen_banks; b++) {
            for (int i = 0; i < pufferl.hypers.num_buffers; i++) {
                puf_zero(&pufferl.frozen_banks[b].buffer_states[i], pufferl.default_stream);
            }
        }
    }
    if (pufferl.curriculum_enabled) {
        curriculum_rollout_begin(&pufferl);
    } else {
        pufferl.vec->log_env_limit = 0;
    }
    static_vec_omp_step(pufferl.vec);
    float sec = (float)(wall_clock() - t0);
    pufferl.profile.accum[PROF_ROLLOUT] += sec * 1000.0f;

    float eval_prof[NUM_EVAL_PROF];
    static_vec_read_profile(pufferl.vec, eval_prof);
    pufferl.profile.accum[PROF_EVAL_GPU] += eval_prof[EVAL_GPU];
    pufferl.profile.accum[PROF_EVAL_ENV] += eval_prof[EVAL_ENV_STEP];
    pufferl.global_step += pufferl.hypers.horizon * pufferl.hypers.total_agents;
}

struct LogSnapshot {
    std::map<std::string, double> env;
    std::map<std::string, double> perf;
};

static LogSnapshot native_log(PuffeRL& pufferl) {
    LogSnapshot out;
    double now = wall_clock();
    pufferl.last_log_time = now;
    pufferl.last_log_step = pufferl.global_step;

    Dict* env_out = log_environments_impl(pufferl);
    for (int i = 0; i < env_out->size; i++) {
        out.env[env_out->items[i].key] = env_out->items[i].value;
    }
    // Reset device losses buffer just like bindings.cu puf_log
    cudaMemset(pufferl.losses_puf.data, 0, numel(pufferl.losses_puf.shape) * sizeof(float));

    float train_total = 0.0f;
    for (int i = 0; i < NUM_PROF; i++) {
        float sec = pufferl.profile.accum[i] / 1000.0f;
        out.perf[PROF_NAMES[i]] = sec;
        if (i >= PROF_TRAIN_MISC) train_total += sec;
    }
    out.perf["train"] = train_total;
    memset(pufferl.profile.accum, 0, sizeof(pufferl.profile.accum));
    return out;
}

static std::unique_ptr<PuffeRL> native_create_pufferl(const ConfigMap& cfg) {
    HypersT hypers = build_hypers(cfg);
    int device_count = 0;
    cudaGetDeviceCount(&device_count);
    if (device_count <= 0) {
        throw std::runtime_error("CUDA is not available (device_count == 0)");
    }
    Dict* vec_dict = section_to_c_dict(cfg, "vec");
    static const std::vector<std::string> kSkipEnv = {
        "holdout_file", "goexplore_p_end", "goexplore_anneal_steps"
    };
    Dict* env_dict = section_to_c_dict(cfg, "env", kSkipEnv);
    if (hypers.critic_obs_size > 0 && !dict_get_unsafe(env_dict, "critic_obs_size")) {
        dict_set(env_dict, strdup("critic_obs_size"), (double)hypers.critic_obs_size);
    }
    std::string env_name = cfg.get_str("base", "env_name", "luminite");
    auto pufferl = create_pufferl_impl(hypers, env_name, vec_dict, env_dict);
    if (!pufferl) {
        throw std::runtime_error("OOM: failed to allocate training or curriculum state buffers");
    }
    return pufferl;
}

static int run_subproc(const std::vector<std::string>& args) {
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& s : args) argv.push_back(const_cast<char*>(s.c_str()));
    argv.push_back(nullptr);
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return 127;
    }
    if (pid == 0) {
        execv(argv[0], argv.data());
        perror("execv");
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return 127;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 128;
}

static void apply_early_device(int argc, char** argv) {
    std::string dev;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--device" && i + 1 < argc) {
            dev = argv[i + 1];
            break;
        }
        if (a.rfind("--device=", 0) == 0) {
            dev = a.substr(9);
            break;
        }
    }
    if (dev.rfind("cuda:", 0) == 0 && !getenv("CUDA_VISIBLE_DEVICES")) {
        std::string idx = dev.substr(5);
        setenv("CUDA_VISIBLE_DEVICES", idx.c_str(), 1);
    }
}

static double vec_mean(const std::vector<double>& v, size_t cap) {
    size_t n = std::min(v.size(), cap);
    if (n == 0) return 0.0;
    double s = 0.0;
    for (size_t i = 0; i < n; i++) s += v[i];
    return s / (double)n;
}

static double vec_std(const std::vector<double>& v, size_t cap) {
    size_t n = std::min(v.size(), cap);
    if (n == 0) return 0.0;
    double m = vec_mean(v, cap);
    double s = 0.0;
    for (size_t i = 0; i < n; i++) {
        double d = v[i] - m;
        s += d * d;
    }
    return std::sqrt(s / (double)n);
}

static bool extract_json_number(const std::string& json_str, const std::string& key, double& out) {
    std::string pat = "\"" + key + "\":";
    size_t pos = json_str.find(pat);
    if (pos == std::string::npos) return false;
    pos += pat.size();
    while (pos < json_str.size() && std::isspace((unsigned char)json_str[pos])) pos++;
    char* end = nullptr;
    double v = std::strtod(json_str.c_str() + pos, &end);
    if (end == json_str.c_str() + pos) return false;
    out = v;
    return true;
}

static std::string read_file_text(const std::string& p) {
    std::ifstream in(p);
    if (!in.is_open()) return "";
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// ============================================================================
// Native LTR1 -> luminite-replay-trace-v1 JSON writer
// ============================================================================

struct TraceMeta {
    uint32_t frames = 0;
    float ret = 0.0f;
    uint32_t milestones = 0;
    int32_t end_stage = 0;
    uint64_t seed = 0;
    std::string scenario;
    int step_errors = 0;
};

static TraceMeta write_trace_json_native(const std::string& trace_json_path,
                                         const std::string& checkpoint,
                                         const std::string& scenarios_file,
                                         int eval_seed, int max_steps, int stall_steps,
                                         int frame_skip, int env_mode, int zero_obs,
                                         int boss_type, const std::string& eval_summary_json) {
    std::string bin_path = trace_json_path + ".ltr";
    FILE* f = fopen(bin_path.c_str(), "rb");
    if (!f) {
        throw std::runtime_error("--record-best-trace: env wrote no trace (" + bin_path + " missing)");
    }
    LumTrHeader h;
    if (fread(&h, sizeof(h), 1, f) != 1 || memcmp(h.magic, "LTR1", 4) != 0 || h.version != 1) {
        fclose(f);
        throw std::runtime_error("Bad LTR1 header in " + bin_path);
    }
    size_t fr = (size_t)h.frames;
    std::vector<float> obs(fr * h.obs_dim);
    std::vector<uint8_t> act(fr * h.num_atns);
    std::vector<float> info(fr * h.info_dim);
    std::vector<uint32_t> ms(fr);
    bool ok = (fr == 0) || (
        fread(obs.data(), sizeof(float), obs.size(), f) == obs.size() &&
        fread(act.data(), 1, act.size(), f) == act.size() &&
        fread(info.data(), sizeof(float), info.size(), f) == info.size() &&
        fread(ms.data(), sizeof(uint32_t), ms.size(), f) == ms.size()
    );
    fclose(f);
    if (!ok) throw std::runtime_error("Truncated LTR1 payload in " + bin_path);

    bool boss = (env_mode == 2);
    int errs = 0;
    if (!boss && h.info_dim > 13) {
        for (size_t i = 0; i < fr; i++) {
            if (info[i * h.info_dim + 13] > 0.0f) errs++;
        }
    }

    mkdir_p(dirname_of(trace_json_path));
    std::string tmp = trace_json_path + ".tmp";
    FILE* out = fopen(tmp.c_str(), "w");
    if (!out) throw std::runtime_error("Failed to open " + tmp + " for writing");

    int ms_count = __builtin_popcount(h.milestones);
    fprintf(out, "{\"format\":\"luminite-replay-trace-v1\"");
    fprintf(out, ",\"source_ltr1\":%s", json_escape(abs_path_str(bin_path)).c_str());
    fprintf(out, ",\"checkpoint\":%s", json_escape(checkpoint.empty() ? "" : abs_path_str(checkpoint)).c_str());
    fprintf(out, ",\"scenarios_file\":%s", json_escape(scenarios_file).c_str());
    fprintf(out, ",\"scenario\":%s", json_escape(h.scenario).c_str());
    fprintf(out, ",\"scen_slot\":%d", h.scen_slot);
    fprintf(out, ",\"seed\":%llu", (unsigned long long)h.seed);
    fprintf(out, ",\"seed_note\":\"episode reset seed; 0 = first episode on the image RNG\"");
    fprintf(out, ",\"eval_seed\":%d,\"env_idx\":%d,\"max_steps\":%d,\"stall_steps\":%d,\"frame_skip\":%d",
            eval_seed, h.env_idx, max_steps, (env_mode == 1 ? stall_steps : 0), frame_skip);
    fprintf(out, ",\"eval_mode\":1,\"env_mode\":%d,\"zero_obs\":%d", env_mode, zero_obs);
    fprintf(out, ",\"frames\":%u,\"return\":%.6f,\"milestones\":%u,\"milestone_count\":%d,\"end_stage\":%d,\"step_errors\":%d",
            h.frames, (double)h.ret, h.milestones, ms_count, h.end_stage, errs);

    fprintf(out, ",\"milestone_names\":[");
    if (!boss) {
        bool first = true;
        for (int b = 0; b < 20; b++) {
            if ((h.milestones >> b) & 1u) {
                fprintf(out, "%s\"%s\"", first ? "" : ",", kMilestoneNames[b]);
                first = false;
            }
        }
    }
    fprintf(out, "]");

    if (boss) {
        double hp_final = (fr > 0 && h.info_dim > 11) ? (double)info[(fr - 1) * h.info_dim + 11] : 0.0;
        fprintf(out, ",\"boss_type\":%d,\"boss_hp_pct\":100,\"boss_kill\":%s,\"boss_hp_frac_final\":%.6f",
                boss_type, (h.end_stage >= 100 ? "true" : "false"), hp_final);
    }

    fprintf(out, ",\"act_sizes\":[");
    for (uint32_t j = 0; j < h.num_atns; j++) {
        fprintf(out, "%s%u", j ? "," : "", h.act_sizes[j]);
    }
    fprintf(out, "],\"actions\":[");
    for (size_t i = 0; i < fr; i++) {
        fprintf(out, "%s[", i ? "," : "");
        for (uint32_t j = 0; j < h.num_atns; j++) {
            fprintf(out, "%s%u", j ? "," : "", (unsigned)act[i * h.num_atns + j]);
        }
        fprintf(out, "]");
    }
    fprintf(out, "],\"step_milestones\":[");
    for (size_t i = 0; i < fr; i++) {
        fprintf(out, "%s%u", i ? "," : "", ms[i]);
    }
    fprintf(out, "],\"info\":[");
    for (size_t i = 0; i < fr; i++) {
        fprintf(out, "%s[", i ? "," : "");
        for (uint32_t j = 0; j < h.info_dim; j++) {
            double v = (double)info[i * h.info_dim + j];
            if (!std::isfinite(v)) v = 0.0;
            fprintf(out, "%s%.6g", j ? "," : "", v);
        }
        fprintf(out, "]");
    }
    fprintf(out, "],\"obs\":[");
    for (size_t i = 0; i < fr; i++) {
        fprintf(out, "%s[", i ? "," : "");
        for (uint32_t j = 0; j < h.obs_dim; j++) {
            double v = (double)obs[i * h.obs_dim + j];
            if (!std::isfinite(v)) v = 0.0;
            fprintf(out, "%s%.6g", j ? "," : "", v);
        }
        fprintf(out, "]");
    }
    fprintf(out, "],\"eval_summary\":%s}\n", eval_summary_json.c_str());
    fclose(out);
    if (rename(tmp.c_str(), trace_json_path.c_str()) != 0) {
        throw std::runtime_error("rename failed for " + trace_json_path);
    }
    printf("[trace] wrote %s frames=%u milestones=%d return=%.3f seed=%llu scenario=%s step_errors=%d\n",
           trace_json_path.c_str(), h.frames, ms_count, (double)h.ret,
           (unsigned long long)h.seed, h.scenario, errs);
    fflush(stdout);

    TraceMeta m;
    m.frames = h.frames;
    m.ret = h.ret;
    m.milestones = h.milestones;
    m.end_stage = h.end_stage;
    m.seed = h.seed;
    m.scenario = h.scenario;
    m.step_errors = errs;
    return m;
}

// ============================================================================
// Subcommand: bc (replaces csrc/nn/scripts/bc.py)
// ============================================================================

static int cmd_bc(int argc, char** argv) {
    std::string config = "configs/prog_t0.cfg";
    std::string data_arg, out_path, init_path, json_out;
    int epochs = 20, max_eps = 0, batch_envs = 16, horizon = 256;
    float lr = 1e-3f, press_weight = 4.0f, rare_weight = 12.0f, rare_freq = 0.02f;

    for (int i = 0; i < argc; i++) {
        std::string a = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(std::string("Missing value for ") + name);
            return argv[++i];
        };
        if (a == "--config") config = need("--config");
        else if (a == "--data") data_arg = need("--data");
        else if (a == "--out") out_path = need("--out");
        else if (a == "--init") init_path = need("--init");
        else if (a == "--epochs") epochs = std::stoi(need("--epochs"));
        else if (a == "--lr") lr = std::stof(need("--lr"));
        else if (a == "--press-weight") press_weight = std::stof(need("--press-weight"));
        else if (a == "--rare-weight") rare_weight = std::stof(need("--rare-weight"));
        else if (a == "--rare-freq") rare_freq = std::stof(need("--rare-freq"));
        else if (a == "--max-eps") max_eps = std::stoi(need("--max-eps"));
        else if (a == "--batch-envs") batch_envs = std::stoi(need("--batch-envs"));
        else if (a == "--horizon") horizon = std::stoi(need("--horizon"));
        else if (a == "--device") (void)need("--device");
        else if (a == "--json-out") json_out = need("--json-out");
        else if (a == "-h" || a == "--help") {
            printf("usage: luminite_nn bc --data FILE.lbc --out WEIGHTS.bin [--config CFG] [--epochs N] [--lr F] [--init W.bin] [--device cuda:0]\n");
            return 0;
        } else {
            throw std::runtime_error("Unknown option for bc: " + a);
        }
    }
    if (data_arg.empty() || out_path.empty()) {
        throw std::runtime_error("bc requires --data FILE.lbc and --out WEIGHTS.bin");
    }
    std::string data_path = resolve_data_path(data_arg, g_repo_root);
    if (!file_exists(data_path)) throw std::runtime_error("LBC1 dataset not found: " + data_path);

    ConfigMap cfg = load_config(config, g_repo_root);
    cfg.set("base", "env_name", "luminite");
    cfg.set_i64("base", "rank", 0);
    cfg.set_i64("base", "world_size", 1);
    cfg.set_i64("base", "gpu_id", 0);
    cfg.set_i64("base", "profile", 0);
    cfg.set_i64("base", "reset_state", 0);
    cfg.set_i64("vec", "total_agents", batch_envs);
    cfg.set_i64("vec", "num_buffers", 1);
    cfg.set_i64("vec", "num_threads", 1);
    cfg.set_i64("env", "sim_backend", 1);
    cfg.set_i64("env", "n_threads", 1);
    cfg.set_i64("env", "eval_mode", 0);
    cfg.set("env", "scenarios_file", "");
    cfg.set_num("env", "goexplore_p", 0.0);
    cfg.set("env", "recycle_path", "");
    cfg.set("env", "dagger_path", "");
    cfg.set_i64("train", "horizon", horizon);
    cfg.set_i64("train", "minibatch_size", batch_envs * horizon);

    auto pufferl = native_create_pufferl(cfg);
    double t0 = wall_clock();
    BcStats st;
    try {
        if (!init_path.empty()) native_load_weights(*pufferl, init_path);
        st = bc_train_impl(*pufferl, data_path, epochs, lr, press_weight, rare_weight, rare_freq, max_eps, true);
        native_save_weights(*pufferl, out_path);
    } catch (...) {
        close_impl(*pufferl);
        throw;
    }
    close_impl(*pufferl);
    double total_wall = wall_clock() - t0;

    std::ostringstream js;
    js << "{\"acc\":[";
    for (int h = 0; h < st.num_atns; h++) {
        if (h) js << ",";
        js << st.acc[h];
    }
    js << "],\"data\":" << json_escape(data_path)
       << ",\"epochs\":" << epochs
       << ",\"eps\":" << st.eps
       << ",\"frames_per_s\":" << st.frames_per_s
       << ",\"init_loss\":" << st.init_loss
       << ",\"loss\":" << st.loss
       << ",\"lr\":" << lr
       << ",\"out\":" << json_escape(abs_path_str(out_path))
       << ",\"steps\":" << st.steps
       << ",\"total_frames\":" << st.total_frames
       << ",\"total_wall_s\":" << total_wall
       << ",\"trained_frames\":" << st.trained_frames
       << ",\"wall_s\":" << st.wall_s << "}";

    printf("[bc] saved %s: epochs=%d lr=%.2e loss=%.4f wall=%.2fs\n",
           out_path.c_str(), epochs, lr, st.loss, st.wall_s);
    printf("JSON_SUMMARY %s\n", js.str().c_str());
    fflush(stdout);
    if (!json_out.empty()) {
        mkdir_p(dirname_of(json_out));
        std::ofstream of(json_out);
        of << js.str() << "\n";
    }
    return 0;
}

// ============================================================================
// Subcommand: eval (replaces csrc/nn/scripts/eval_full_fidelity.py)
// ============================================================================

static int cmd_eval(int argc, char** argv) {
    std::string checkpoint, scenario, scenarios_file, config, json_out, record_best_trace;
    int env_mode = 0, boss_type = 50, zero_obs = 0, client = 0;
    int num_envs = 8, num_buffers = 2, episodes = 8, max_steps = 1000, stall_steps = 0;
    int full_tile_updates = 0, sim_backend = 1, seed = 42, deterministic = 0;

    for (int i = 0; i < argc; i++) {
        std::string a = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(std::string("Missing value for ") + name);
            return argv[++i];
        };
        if (a == "--checkpoint") checkpoint = need("--checkpoint");
        else if (a == "--scenario") scenario = need("--scenario");
        else if (a == "--scenarios-file") scenarios_file = need("--scenarios-file");
        else if (a == "--env-mode") env_mode = std::stoi(need("--env-mode"));
        else if (a == "--config") config = need("--config");
        else if (a == "--boss-type") boss_type = std::stoi(need("--boss-type"));
        else if (a == "--zero-obs") zero_obs = std::stoi(need("--zero-obs"));
        else if (a == "--client") client = std::stoi(need("--client"));
        else if (a == "--num-envs") num_envs = std::stoi(need("--num-envs"));
        else if (a == "--num-buffers") num_buffers = std::stoi(need("--num-buffers"));
        else if (a == "--episodes") episodes = std::stoi(need("--episodes"));
        else if (a == "--max-steps") max_steps = std::stoi(need("--max-steps"));
        else if (a == "--stall-steps") stall_steps = std::stoi(need("--stall-steps"));
        else if (a == "--device") (void)need("--device");
        else if (a == "--deterministic") deterministic = std::stoi(need("--deterministic"));
        else if (a == "--full-tile-updates") full_tile_updates = 1;
        else if (a == "--sim-backend") sim_backend = std::stoi(need("--sim-backend"));
        else if (a == "--seed") seed = std::stoi(need("--seed"));
        else if (a == "--json-out") json_out = need("--json-out");
        else if (a == "--record-best-trace") record_best_trace = need("--record-best-trace");
        else if (a == "-h" || a == "--help") {
            printf("usage: luminite_nn eval --config CFG --checkpoint W.bin [--episodes N] [--client 0|1] [--zero-obs 0|1] [--json-out FILE] [--record-best-trace FILE]\n");
            return 0;
        } else {
            throw std::runtime_error("Unknown option for eval: " + a);
        }
    }
    if (!record_best_trace.empty()) {
        if (env_mode != 1 && env_mode != 2) {
            throw std::runtime_error("--record-best-trace needs --env-mode 1 or 2");
        }
        std::string ltr = record_best_trace + ".ltr";
        unlink(ltr.c_str());
    }
    if (config.empty()) {
        config = (env_mode == 2) ? "configs/boss_eoc.cfg" : "configs/prog_t0.cfg";
    }
    ConfigMap cfg = load_config(config, g_repo_root);
    std::string holdout_from_cfg = cfg.get_str("env", "holdout_file", "");

    cfg.set("base", "env_name", "luminite");
    cfg.set_i64("base", "rank", 0);
    cfg.set_i64("base", "world_size", 1);
    cfg.set_i64("base", "gpu_id", 0);
    cfg.set_i64("base", "profile", 0);
    cfg.set_i64("base", "cudagraphs", -1);
    cfg.set_i64("base", "reset_state", 0);

    if (num_envs < num_buffers) num_buffers = std::max(1, num_envs);
    if (num_envs % num_buffers != 0) num_buffers = 1;
    cfg.set_i64("vec", "total_agents", num_envs);
    cfg.set_i64("vec", "num_buffers", num_buffers);

    cfg.set_i64("env", "sim_backend", sim_backend);
    cfg.set_i64("env", "client_mode", client);
    cfg.set_i64("env", "max_steps", max_steps);
    cfg.set_i64("env", "stall_steps", env_mode == 1 ? stall_steps : 0);
    cfg.set_i64("env", "seed", seed);
    cfg.set_i64("env", "env_mode", env_mode);
    if (env_mode == 1 || env_mode == 2) cfg.set_i64("env", "critic_obs_size", 32);
    if (env_mode == 2) {
        cfg.set_i64("env", "boss_type", boss_type);
        cfg.set_i64("env", "boss_hp_pct", 100);
    }
    cfg.set_i64("env", "zero_obs", zero_obs);

    if (!scenario.empty()) {
        cfg.set("env", "scenario", resolve_data_path(scenario, g_repo_root));
        cfg.set("env", "scenarios_file", "");
    } else if (!scenarios_file.empty()) {
        cfg.set("env", "scenarios_file", resolve_data_path(scenarios_file, g_repo_root));
    } else if (!holdout_from_cfg.empty()) {
        cfg.set("env", "scenarios_file", holdout_from_cfg);
    }

    // Strict full-fidelity gate invariants: zero fast-path relaxations allowed.
    cfg.set_i64("env", "eval_mode", 1);
    cfg.set_i64("env", "liquid_radius", 0);
    cfg.set_i64("env", "skip_dust", 0);
    cfg.set_i64("env", "skip_dirty", 0);
    cfg.set_i64("env", "skip_light", 0);
    cfg.set_num("env", "goexplore_p", 0.0);
    cfg.set("env", "recycle_path", "");
    cfg.set("env", "dagger_path", "");
    cfg.set_i64("env", "tile_updates", full_tile_updates ? 1 : 0);
    cfg.set("env", "trace_path", record_best_trace.empty() ? "" : (record_best_trace + ".ltr"));

    int frame_skip = get_int(cfg, "env", "frame_skip", 4);
    int eval_horizon = std::min(max_steps, 256);
    cfg.set_i64("train", "horizon", eval_horizon);
    cfg.set_i64("train", "minibatch_size", eval_horizon);
    validate_luminite_eval_cfg(cfg);

    auto pufferl = native_create_pufferl(cfg);
    std::vector<double> ep_returns, ep_lengths, kills_list, cells_list, err_list, milestone_vals;
    std::map<std::string, std::vector<double>> milestone_rates;
    std::map<std::string, std::vector<double>> boss_vals;
    for (const char* k : kBossKeys) boss_vals[k] = {};

    int n_done = 0;
    double wall_s = 0.0;
    long total_steps = 0;
    try {
        if (!checkpoint.empty()) native_load_weights(*pufferl, checkpoint);
        double t0 = wall_clock();
        long steps0 = pufferl->global_step;
        while (n_done < episodes) {
            native_rollouts(*pufferl);
            LogSnapshot lg = native_log(*pufferl);
            int n_ep = 0;
            auto nit = lg.env.find("n");
            if (nit != lg.env.end()) n_ep = (int)std::llround(nit->second);
            if (n_ep > 0) {
                auto push_n = [&](const std::string& key, std::vector<double>& dst) {
                    auto it = lg.env.find(key);
                    if (it != lg.env.end() && std::isfinite(it->second)) {
                        for (int k = 0; k < n_ep; k++) dst.push_back(it->second);
                    }
                };
                push_n("episode_return", ep_returns);
                push_n("episode_length", ep_lengths);
                push_n("kills", kills_list);
                push_n("cells", cells_list);
                push_n("err_rate", err_list);
                push_n("milestones", milestone_vals);
                for (const auto& kv : lg.env) {
                    if ((kv.first.rfind("milestone", 0) == 0 || kv.first.rfind("m_", 0) == 0) &&
                        std::isfinite(kv.second)) {
                        auto& vec = milestone_rates[kv.first];
                        for (int k = 0; k < n_ep; k++) vec.push_back(kv.second);
                    }
                }
                for (const char* bk : kBossKeys) push_n(bk, boss_vals[bk]);
                n_done += n_ep;
            }
        }
        wall_s = wall_clock() - t0;
        total_steps = pufferl->global_step - steps0;
    } catch (...) {
        close_impl(*pufferl);
        throw;
    }
    close_impl(*pufferl);

    size_t cap = (size_t)episodes;
    double mean_ret = vec_mean(ep_returns, cap);
    double std_ret  = vec_std(ep_returns, cap);
    double mean_len = vec_mean(ep_lengths, cap);
    double mean_err = vec_mean(err_list, cap);
    double sps = (wall_s > 0.0) ? ((double)total_steps / wall_s) : 0.0;

    std::ostringstream js;
    js << "{"
       << "\"client\":" << client
       << ",\"deterministic\":" << deterministic
       << ",\"env_mode\":" << env_mode
       << ",\"episodes\":" << std::min(n_done, episodes)
       << ",\"errors\":" << mean_err
       << ",\"eval_mode\":1"
       << ",\"liquid_radius\":0"
       << ",\"mean_len\":" << mean_len
       << ",\"mean_return\":" << mean_ret
       << ",\"num_envs\":" << num_envs
       << ",\"skip_dirty\":0"
       << ",\"skip_dust\":0"
       << ",\"sps\":" << sps
       << ",\"stall_steps\":" << (env_mode == 1 ? stall_steps : 0)
       << ",\"std_return\":" << std_ret
       << ",\"tile_updates\":" << (full_tile_updates ? 1 : 0)
       << ",\"wall_s\":" << wall_s
       << ",\"zero_obs\":" << zero_obs;

    if (env_mode == 0) {
        js << ",\"mean_cells\":" << vec_mean(cells_list, cap)
           << ",\"mean_kills\":" << vec_mean(kills_list, cap);
    } else if (env_mode == 2) {
        for (const char* bk : kBossKeys) {
            js << ",\"" << bk << "\":" << vec_mean(boss_vals[bk], cap);
        }
    } else {
        js << ",\"mean_milestones\":" << vec_mean(milestone_vals, cap)
           << ",\"milestone_rates\":{";
        bool first = true;
        for (const auto& kv : milestone_rates) {
            if (!first) js << ",";
            first = false;
            js << json_escape(kv.first) << ":" << vec_mean(kv.second, cap);
        }
        js << "}";
    }
    js << "}";
    std::string summary_json = js.str();

    printf("\n=== Full-Fidelity Eval Gate Summary ===\n");
    printf("  %-20s : %d\n", "eval_mode", 1);
    printf("  %-20s : lr=0 dust=0 dirty=0\n", "fastpath");
    printf("  %-20s : %d / %d\n", "env_mode / client", env_mode, client);
    printf("  %-20s : %d\n", "zero_obs", zero_obs);
    printf("  %-20s : %d / %d\n", "episodes / envs", std::min(n_done, episodes), num_envs);
    printf("  %-20s : %.4f +/- %.4f\n", "mean_return", mean_ret, std_ret);
    printf("  %-20s : %.1f\n", "mean_len", mean_len);
    printf("  %-20s : %.4f\n", "errors", mean_err);
    printf("  %-20s : %.1f / %.2fs\n", "sps / wall_s", sps, wall_s);
    if (env_mode == 0) {
        printf("  %-20s : %.3f\n", "mean_kills", vec_mean(kills_list, cap));
        printf("  %-20s : %.2f\n", "mean_cells", vec_mean(cells_list, cap));
    } else if (env_mode == 2) {
        for (const char* bk : kBossKeys) {
            printf("  %-20s : %.4f\n", bk, vec_mean(boss_vals[bk], cap));
        }
    } else {
        printf("  %-20s : %.3f\n", "mean_milestones", vec_mean(milestone_vals, cap));
        for (const auto& kv : milestone_rates) {
            printf("  %-20s : %.3f\n", kv.first.c_str(), vec_mean(kv.second, cap));
        }
    }
    printf("\nJSON_SUMMARY %s\n", summary_json.c_str());
    fflush(stdout);

    if (!record_best_trace.empty()) {
        write_trace_json_native(record_best_trace, checkpoint, scenarios_file, seed,
                                max_steps, stall_steps, frame_skip, env_mode, zero_obs,
                                boss_type, summary_json);
    }
    if (!json_out.empty()) {
        mkdir_p(dirname_of(json_out));
        std::ofstream of(json_out);
        of << summary_json << "\n";
    }
    return 0;
}

// ============================================================================
// Subcommand: dagger (replaces csrc/nn/scripts/collect_dagger.py)
// ============================================================================

static int cmd_dagger(int argc, char** argv) {
    std::string config, checkpoint, scenarios_file, out_path;
    int episodes = 96, num_envs = 16, num_buffers = 2, n_threads = 4;
    int max_steps = 6000, stall_steps = 1500, client = 1, skip_light = 0, wood_target = 48, seed = 42;
    double beta = 0.25;

    for (int i = 0; i < argc; i++) {
        std::string a = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(std::string("Missing value for ") + name);
            return argv[++i];
        };
        if (a == "--config") config = need("--config");
        else if (a == "--checkpoint") checkpoint = need("--checkpoint");
        else if (a == "--scenarios-file") scenarios_file = need("--scenarios-file");
        else if (a == "--out") out_path = need("--out");
        else if (a == "--episodes") episodes = std::stoi(need("--episodes"));
        else if (a == "--beta") beta = std::stod(need("--beta"));
        else if (a == "--num-envs") num_envs = std::stoi(need("--num-envs"));
        else if (a == "--num-buffers") num_buffers = std::stoi(need("--num-buffers"));
        else if (a == "--n-threads") n_threads = std::stoi(need("--n-threads"));
        else if (a == "--max-steps") max_steps = std::stoi(need("--max-steps"));
        else if (a == "--stall-steps") stall_steps = std::stoi(need("--stall-steps"));
        else if (a == "--client") client = std::stoi(need("--client"));
        else if (a == "--skip-light") skip_light = std::stoi(need("--skip-light"));
        else if (a == "--wood-target") wood_target = std::stoi(need("--wood-target"));
        else if (a == "--seed") seed = std::stoi(need("--seed"));
        else if (a == "--device") (void)need("--device");
        else if (a == "-h" || a == "--help") {
            printf("usage: luminite_nn dagger --config CFG --checkpoint W.bin --scenarios-file TXT --out OUT.lbc [--episodes N] [--beta F]\n");
            return 0;
        } else {
            throw std::runtime_error("Unknown option for dagger: " + a);
        }
    }
    if (config.empty() || checkpoint.empty() || scenarios_file.empty() || out_path.empty()) {
        throw std::runtime_error("dagger requires --config, --checkpoint, --scenarios-file, --out");
    }

    ConfigMap cfg = load_config(config, g_repo_root);
    cfg.set("base", "env_name", "luminite");
    cfg.set_i64("base", "rank", 0);
    cfg.set_i64("base", "world_size", 1);
    cfg.set_i64("base", "gpu_id", 0);
    cfg.set_i64("base", "profile", 0);
    cfg.set_i64("base", "cudagraphs", -1);
    cfg.set_i64("base", "reset_state", 0);

    cfg.set_i64("vec", "total_agents", num_envs);
    cfg.set_i64("vec", "num_buffers", num_buffers);
    cfg.set_i64("vec", "num_threads", std::max(2, n_threads));

    cfg.set_i64("env", "env_mode", 1);
    cfg.set_i64("env", "sim_backend", 1);
    cfg.set_i64("env", "eval_mode", 0);
    cfg.set_i64("env", "passthrough_reset", 0);
    cfg.set_i64("env", "n_threads", n_threads);
    cfg.set("env", "scenarios_file", resolve_data_path(scenarios_file, g_repo_root));
    cfg.set_i64("env", "client_mode", client);
    cfg.set_i64("env", "skip_light", skip_light);
    cfg.set_i64("env", "skip_dust", client ? 0 : 1);
    cfg.set_i64("env", "skip_dirty", client ? 0 : 1);
    cfg.set_i64("env", "liquid_radius", client ? 0 : 200);
    cfg.set_i64("env", "max_steps", max_steps);
    cfg.set_i64("env", "stall_steps", stall_steps);
    cfg.set_num("env", "goexplore_p", 0.0);
    cfg.set_i64("env", "seed", seed);
    cfg.set("env", "recycle_path", "");
    cfg.set("env", "dagger_path", abs_path_str(out_path));
    cfg.set_num("env", "dagger_beta", beta);
    cfg.set_i64("env", "dagger_max_eps", episodes);
    cfg.set_i64("env", "dagger_wood_target", wood_target);

    cfg.set_i64("train", "horizon", 256);
    cfg.set_i64("train", "minibatch_size", 256);
    cfg.set_i64("train", "seed", seed);

    mkdir_p(dirname_of(out_path));
    auto pufferl = native_create_pufferl(cfg);
    int done_eps = 0;
    double wall_s = 0.0;
    long steps = 0;
    try {
        native_load_weights(*pufferl, abs_path_str(checkpoint));
        double t0 = wall_clock();
        long steps0 = pufferl->global_step;
        int target_eps = episodes + std::max(8, num_envs);
        std::string meta_p = out_path + ".meta.jsonl";
        while (done_eps < target_eps) {
            native_rollouts(*pufferl);
            LogSnapshot lg = native_log(*pufferl);
            auto nit = lg.env.find("n");
            if (nit != lg.env.end() && nit->second > 0) done_eps += (int)std::llround(nit->second);
            if (file_exists(out_path) && file_exists(meta_p)) {
                std::ifstream mf(meta_p);
                int lines = 0;
                std::string ln;
                while (std::getline(mf, ln)) lines++;
                if (lines >= episodes) break;
            }
        }
        wall_s = wall_clock() - t0;
        steps = pufferl->global_step - steps0;
    } catch (...) {
        close_impl(*pufferl);
        throw;
    }
    close_impl(*pufferl);

    struct stat st = {};
    double size_mb = (stat(out_path.c_str(), &st) == 0) ? (double)st.st_size / (1024.0 * 1024.0) : 0.0;
    double sps = (wall_s > 0.0) ? ((double)steps / wall_s) : 0.0;
    printf("[collect_dagger] DONE %s client=%d beta=%.2f done_eps=%d steps=%ld wall_s=%.1f sps=%.0f size_mb=%.1f\n",
           out_path.c_str(), client, beta, done_eps, steps, wall_s, sps, size_mb);
    return 0;
}

// ============================================================================
// Subcommand: train-prog (replaces csrc/nn/scripts/train_prog.py)
// ============================================================================

struct ProgArgs {
    std::string config = "configs/prog_t0.cfg";
    std::string device = "cuda:0";
    long long total_timesteps = -1;
    int num_envs = -1, buffers = -1, max_steps = -1, stall_steps = -1, skip_light = -1;
    long long eval_every_steps = 2000000;
    int eval_episodes = 16, eval_num_envs = 8;
    std::string holdout_file, train_file, init_weights, resume_state, bc_file;
    int refresh_ref_anchor = 0, critic_warmup_epochs = -1;
    double ref_kl_coef = -1.0, ref_kl_end = -1.0, ent_coef = -1.0, ent_target = -1.0, lr = -1.0;
    long long ref_kl_anneal_steps = -1;
    int bc_epochs = 10;
    float bc_lr = 0.003f;
    double goexplore_p = -1.0, goexplore_p_end = -1.0, goexplore_decay = -1.0;
    long long goexplore_anneal_steps = -1;
    int recycle_min_stage = -1, recycle_max_eps = 256, recycle_flush_every = 8;
    std::string recycle_path, bc_starter;
    long long distill_every_steps = 0;
    int distill_epochs = 2, distill_min_eps = 8, bc_starter_max_eps = 0;
    float distill_lr = 0.001f;
    int seed = 42;
    std::string seeds_csv, out_dir;
    bool worker_run = false;
    std::string seed_out_dir, worker_json_out;
};

static double goexplore_p_at(double start_p, double end_p, long long anneal_steps, long long steps_done) {
    if (anneal_steps <= 0 || end_p < 0.0) return start_p;
    double frac = std::min(1.0, std::max(0.0, (double)steps_done / (double)anneal_steps));
    return start_p + (end_p - start_p) * frac;
}

static std::string run_prog_holdout_eval(const ProgArgs& a, const ConfigMap& raw_cfg,
                                         const std::string& ckpt_path, const std::string& eval_json) {
    std::string holdout = !a.holdout_file.empty() ? resolve_data_path(a.holdout_file, g_repo_root)
                                                  : raw_cfg.get_str("env", "holdout_file", "");
    int eval_client = get_int(raw_cfg, "eval", "client", 0);
    int eval_ms = (a.max_steps > 0) ? a.max_steps
                                    : get_int(raw_cfg, "eval", "max_steps",
                                              get_int(raw_cfg, "env", "max_steps", 2000));
    std::vector<std::string> cmd = {
        g_self_exe, "eval",
        "--checkpoint", ckpt_path,
        "--config", resolve_config_path(a.config, g_repo_root),
        "--scenarios-file", holdout,
        "--env-mode", "1",
        "--client", std::to_string(eval_client),
        "--num-envs", std::to_string(a.eval_num_envs),
        "--episodes", std::to_string(a.eval_episodes),
        "--max-steps", std::to_string(eval_ms),
        "--device", a.device,
        "--seed", std::to_string(a.seed),
        "--json-out", eval_json
    };
    int rc = run_subproc(cmd);
    if (rc != 0) throw std::runtime_error("holdout eval failed with rc=" + std::to_string(rc));
    return read_file_text(eval_json);
}

static int run_prog_worker(const ProgArgs& a) {
    mkdir_p(a.seed_out_dir);
    std::string traj_path = a.seed_out_dir + "/trajectory.jsonl";
    std::string latest_ckpt = a.seed_out_dir + "/latest.bin";
    std::string best_ckpt = a.seed_out_dir + "/best_holdout.bin";
    std::string best_ret_ckpt = a.seed_out_dir + "/best_return.bin";
    std::string latest_state = a.seed_out_dir + "/latest.state";
    std::string best_state = a.seed_out_dir + "/best_holdout.state";
    std::string best_ret_state = a.seed_out_dir + "/best_return.state";
    std::string eval_json = a.seed_out_dir + "/holdout_eval.json";

    ConfigMap raw_cfg = load_config(a.config, g_repo_root);
    ConfigMap cfg = raw_cfg;
    cfg.set("base", "env_name", "luminite");
    cfg.set_i64("base", "rank", 0);
    cfg.set_i64("base", "world_size", 1);
    cfg.set_i64("base", "gpu_id", 0);
    cfg.set_i64("base", "profile", 0);
    cfg.set_i64("base", "reset_state", 0);
    if (!cfg.has("base", "cudagraphs")) cfg.set_i64("base", "cudagraphs", 2);

    if (a.num_envs > 0) cfg.set_i64("vec", "total_agents", a.num_envs);
    if (a.buffers > 0) cfg.set_i64("vec", "num_buffers", a.buffers);
    int num_envs = get_int(cfg, "vec", "total_agents", 64);

    cfg.set_i64("env", "sim_backend", 1);
    cfg.set_i64("env", "eval_mode", 0);
    cfg.set_i64("env", "env_mode", 1);
    if (a.max_steps > 0) cfg.set_i64("env", "max_steps", a.max_steps);
    if (a.stall_steps >= 0) cfg.set_i64("env", "stall_steps", a.stall_steps);
    cfg.set_i64("env", "seed", a.seed);
    if (!a.train_file.empty()) cfg.set("env", "scenarios_file", resolve_data_path(a.train_file, g_repo_root));
    if (a.goexplore_p >= 0.0) cfg.set_num("env", "goexplore_p", a.goexplore_p);
    if (a.goexplore_decay >= 0.0) cfg.set_num("env", "goexplore_decay", a.goexplore_decay);
    if (a.skip_light >= 0) cfg.set_i64("env", "skip_light", a.skip_light);
    std::string rpath = !a.recycle_path.empty() ? a.recycle_path : (a.seed_out_dir + "/recycle.lbc");
    if (a.recycle_min_stage >= 0) {
        cfg.set("env", "recycle_path", rpath);
        cfg.set_i64("env", "recycle_min_stage", std::max(0, a.recycle_min_stage));
        cfg.set_i64("env", "recycle_max_eps", a.recycle_max_eps);
        cfg.set_i64("env", "recycle_flush_every", a.recycle_flush_every);
    } else {
        cfg.set("env", "recycle_path", "");
    }

    if (a.lr >= 0.0) cfg.set_num("train", "learning_rate", a.lr);
    if (a.ref_kl_coef >= 0.0) cfg.set_num("train", "ref_kl_coef", a.ref_kl_coef);
    if (a.ref_kl_end >= 0.0) cfg.set_num("train", "ref_kl_end", a.ref_kl_end);
    if (a.ref_kl_anneal_steps >= 0) cfg.set_i64("train", "ref_kl_anneal_steps", a.ref_kl_anneal_steps);
    if (a.ent_coef >= 0.0) cfg.set_num("train", "ent_coef", a.ent_coef);
    if (a.ent_target >= 0.0) cfg.set_num("train", "ent_target", a.ent_target);
    if (a.critic_warmup_epochs >= 0) cfg.set_i64("train", "critic_warmup_epochs", a.critic_warmup_epochs);

    long long total_timesteps = (a.total_timesteps > 0)
        ? a.total_timesteps : get_i64(cfg, "train", "total_timesteps", 50000000LL);
    cfg.set_i64("train", "total_timesteps", total_timesteps);
    int horizon = get_int(cfg, "train", "horizon", 256);
    if (total_timesteps < (long long)num_envs * horizon) {
        horizon = std::max(32, std::min(horizon, (int)(total_timesteps / std::max(1, num_envs))));
        cfg.set_i64("train", "horizon", horizon);
    }
    int mb = get_int(cfg, "train", "minibatch_size", 16384);
    if (mb > horizon * num_envs || (mb % horizon) != 0) {
        int mult = std::min(num_envs, std::max(1, mb / std::max(1, horizon)));
        cfg.set_i64("train", "minibatch_size", horizon * mult);
    }
    validate_luminite_eval_cfg(cfg);

    auto pufferl = native_create_pufferl(cfg);
    double best_milestones = -1.0;
    double best_return = -std::numeric_limits<double>::infinity();
    double best_ret_only = -std::numeric_limits<double>::infinity();
    std::string best_eval_json = "null", last_eval_json = "null";
    long long steps_done = 0;

    try {
        if (!a.resume_state.empty()) {
            StateLoadInfo st = native_load_state(*pufferl, a.resume_state);
            if (a.refresh_ref_anchor || !st.ref_restored) {
                snapshot_ref_anchor_impl(*pufferl);
            }
        } else if (!a.init_weights.empty()) {
            native_load_weights(*pufferl, a.init_weights);
            snapshot_ref_anchor_impl(*pufferl);
        } else if (!a.bc_file.empty()) {
            BcStats bs = bc_train_impl(*pufferl, a.bc_file, a.bc_epochs, a.bc_lr, 4.0f, 6.0f, 0.05f, 0, true);
            printf("[goexplore_prog] bc_train: loss=%.4f wall=%.2fs\n", bs.loss, bs.wall_s);
            fflush(stdout);
        }

        // Warmup (CUDA graph capture)
        native_rollouts(*pufferl);
        train_impl(*pufferl);
        (void)native_log(*pufferl);

        long long steps0 = pufferl->global_step;
        double t0 = wall_clock();
        long long next_eval_step = (a.eval_every_steps > 0) ? a.eval_every_steps : total_timesteps;
        double ge_start_p = get_double(cfg, "env", "goexplore_p", 0.5);
        double ge_end_p = (a.goexplore_p_end >= 0.0) ? a.goexplore_p_end
                                                     : get_double(raw_cfg, "env", "goexplore_p_end", -1.0);
        long long ge_anneal = (a.goexplore_anneal_steps >= 0)
            ? a.goexplore_anneal_steps : get_i64(raw_cfg, "env", "goexplore_anneal_steps", 0);
        double cur_ge_p = ge_start_p;
        int epoch = 0;

        std::ofstream jf(traj_path);
        while ((pufferl->global_step - steps0) < total_timesteps) {
            double ep_t0 = wall_clock();
            native_rollouts(*pufferl);
            train_impl(*pufferl);
            LogSnapshot lg = native_log(*pufferl);
            epoch++;

            steps_done = pufferl->global_step - steps0;
            double wall_s = wall_clock() - t0;
            double ep_wall_s = wall_clock() - ep_t0;
            double sps = (wall_s > 0.0) ? ((double)steps_done / wall_s) : 0.0;

            if (ge_anneal > 0 && ge_end_p >= 0.0) {
                double new_p = goexplore_p_at(ge_start_p, ge_end_p, ge_anneal, steps_done);
                if (std::fabs(new_p - cur_ge_p) > 1e-6) {
                    luminite_set_param("goexplore_p", new_p);
                    cur_ge_p = new_p;
                }
            }

            std::ostringstream rec;
            rec << "{\"epoch\":" << epoch
                << ",\"epoch_s\":" << ep_wall_s
                << ",\"goexplore_p\":" << cur_ge_p
                << ",\"seed\":" << a.seed
                << ",\"sps\":" << sps
                << ",\"steps\":" << steps_done
                << ",\"train_return\":" << (lg.env.count("episode_return") ? lg.env["episode_return"] : 0.0)
                << ",\"t0_milestones\":" << (lg.env.count("t0_milestones") ? lg.env["t0_milestones"] : 0.0)
                << ",\"wall_s\":" << wall_s;

            bool is_final = (steps_done >= total_timesteps);
            if (steps_done >= next_eval_step || is_final) {
                native_save_weights(*pufferl, latest_ckpt);
                native_save_state(*pufferl, latest_state);
                std::string hj = run_prog_holdout_eval(a, raw_cfg, latest_ckpt, eval_json);
                last_eval_json = hj;
                double hm = 0.0, hr = 0.0;
                extract_json_number(hj, "mean_milestones", hm);
                extract_json_number(hj, "mean_return", hr);
                rec << ",\"holdout\":" << hj;

                std::string step_ckpt = a.seed_out_dir + "/eval_" + std::to_string(steps_done / 1000000LL) + "M.bin";
                native_save_weights(*pufferl, step_ckpt);
                if (hm > best_milestones || (hm == best_milestones && hr > best_return)) {
                    best_milestones = hm;
                    best_return = hr;
                    best_eval_json = hj;
                    native_save_weights(*pufferl, best_ckpt);
                    native_save_state(*pufferl, best_state);
                }
                if (hr > best_ret_only) {
                    best_ret_only = hr;
                    native_save_weights(*pufferl, best_ret_ckpt);
                    native_save_state(*pufferl, best_ret_state);
                }
                if (a.eval_every_steps > 0) {
                    while (next_eval_step <= steps_done) next_eval_step += a.eval_every_steps;
                }
            }
            rec << "}\n";
            jf << rec.str();
            jf.flush();
        }
    } catch (...) {
        close_impl(*pufferl);
        throw;
    }
    close_impl(*pufferl);

    if (!a.worker_json_out.empty()) {
        std::ofstream sf(a.worker_json_out);
        sf << "{\"best_checkpoint\":" << json_escape(file_exists(best_ckpt) ? best_ckpt : latest_ckpt)
           << ",\"best_holdout\":" << best_eval_json
           << ",\"last_holdout\":" << last_eval_json
           << ",\"seed\":" << a.seed
           << ",\"steps\":" << steps_done
           << ",\"trajectory_jsonl\":" << json_escape(traj_path) << "}\n";
    }
    return 0;
}

static int cmd_train_prog(int argc, char** argv) {
    ProgArgs a;
    for (int i = 0; i < argc; i++) {
        std::string arg = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(std::string("Missing value for ") + name);
            return argv[++i];
        };
        if (arg == "--config") a.config = need("--config");
        else if (arg == "--device") a.device = need("--device");
        else if (arg == "--total-timesteps") a.total_timesteps = std::stoll(need("--total-timesteps"));
        else if (arg == "--num-envs") a.num_envs = std::stoi(need("--num-envs"));
        else if (arg == "--buffers") a.buffers = std::stoi(need("--buffers"));
        else if (arg == "--max-steps") a.max_steps = std::stoi(need("--max-steps"));
        else if (arg == "--stall-steps") a.stall_steps = std::stoi(need("--stall-steps"));
        else if (arg == "--eval-every-steps") a.eval_every_steps = std::stoll(need("--eval-every-steps"));
        else if (arg == "--eval-episodes") a.eval_episodes = std::stoi(need("--eval-episodes"));
        else if (arg == "--eval-num-envs") a.eval_num_envs = std::stoi(need("--eval-num-envs"));
        else if (arg == "--holdout-file") a.holdout_file = need("--holdout-file");
        else if (arg == "--train-file") a.train_file = need("--train-file");
        else if (arg == "--init-weights") a.init_weights = need("--init-weights");
        else if (arg == "--resume-state") a.resume_state = need("--resume-state");
        else if (arg == "--refresh-ref-anchor") a.refresh_ref_anchor = std::stoi(need("--refresh-ref-anchor"));
        else if (arg == "--critic-warmup-epochs") a.critic_warmup_epochs = std::stoi(need("--critic-warmup-epochs"));
        else if (arg == "--ref-kl-coef") a.ref_kl_coef = std::stod(need("--ref-kl-coef"));
        else if (arg == "--ref-kl-end") a.ref_kl_end = std::stod(need("--ref-kl-end"));
        else if (arg == "--ref-kl-anneal-steps") a.ref_kl_anneal_steps = std::stoll(need("--ref-kl-anneal-steps"));
        else if (arg == "--bc-file") a.bc_file = need("--bc-file");
        else if (arg == "--bc-epochs") a.bc_epochs = std::stoi(need("--bc-epochs"));
        else if (arg == "--bc-lr") a.bc_lr = std::stof(need("--bc-lr"));
        else if (arg == "--goexplore-p") a.goexplore_p = std::stod(need("--goexplore-p"));
        else if (arg == "--goexplore-p-end") a.goexplore_p_end = std::stod(need("--goexplore-p-end"));
        else if (arg == "--goexplore-anneal-steps") a.goexplore_anneal_steps = std::stoll(need("--goexplore-anneal-steps"));
        else if (arg == "--goexplore-decay") a.goexplore_decay = std::stod(need("--goexplore-decay"));
        else if (arg == "--lr") a.lr = std::stod(need("--lr"));
        else if (arg == "--ent-coef") a.ent_coef = std::stod(need("--ent-coef"));
        else if (arg == "--ent-target") a.ent_target = std::stod(need("--ent-target"));
        else if (arg == "--skip-light") a.skip_light = std::stoi(need("--skip-light"));
        else if (arg == "--recycle-min-stage") a.recycle_min_stage = std::stoi(need("--recycle-min-stage"));
        else if (arg == "--recycle-path") a.recycle_path = need("--recycle-path");
        else if (arg == "--recycle-max-eps") a.recycle_max_eps = std::stoi(need("--recycle-max-eps"));
        else if (arg == "--recycle-flush-every") a.recycle_flush_every = std::stoi(need("--recycle-flush-every"));
        else if (arg == "--distill-every-steps") a.distill_every_steps = std::stoll(need("--distill-every-steps"));
        else if (arg == "--distill-epochs") a.distill_epochs = std::stoi(need("--distill-epochs"));
        else if (arg == "--distill-lr") a.distill_lr = std::stof(need("--distill-lr"));
        else if (arg == "--distill-min-eps") a.distill_min_eps = std::stoi(need("--distill-min-eps"));
        else if (arg == "--bc-starter") a.bc_starter = need("--bc-starter");
        else if (arg == "--bc-starter-max-eps") a.bc_starter_max_eps = std::stoi(need("--bc-starter-max-eps"));
        else if (arg == "--seed") a.seed = std::stoi(need("--seed"));
        else if (arg == "--seeds") a.seeds_csv = need("--seeds");
        else if (arg == "--out-dir") a.out_dir = need("--out-dir");
        else if (arg == "--worker-run") a.worker_run = true;
        else if (arg == "--seed-out-dir") a.seed_out_dir = need("--seed-out-dir");
        else if (arg == "--worker-json-out") a.worker_json_out = need("--worker-json-out");
        else if (arg == "-h" || arg == "--help") {
            printf("usage: luminite_nn train-prog --config CFG [--total-timesteps N] [--out-dir DIR] [--device cuda:0]\n");
            return 0;
        } else {
            throw std::runtime_error("Unknown option for train-prog: " + arg);
        }
    }
    if (!a.resume_state.empty() && (!a.init_weights.empty() || !a.bc_file.empty())) {
        throw std::runtime_error("--resume-state is exclusive with --init-weights / --bc-file");
    }
    if (a.worker_run) return run_prog_worker(a);

    std::vector<int> seeds;
    if (!a.seeds_csv.empty()) {
        std::stringstream ss(a.seeds_csv);
        std::string item;
        while (std::getline(ss, item, ',')) {
            std::string t = trim(item);
            if (!t.empty()) seeds.push_back(std::stoi(t));
        }
    }
    if (seeds.empty()) seeds.push_back(a.seed);

    std::string out_dir = a.out_dir;
    if (out_dir.empty()) {
        out_dir = g_repo_root + "/out/train/prog_" + std::to_string((long)getpid());
    }
    mkdir_p(out_dir);

    std::vector<std::string> results;
    for (int s : seeds) {
        ProgArgs wa = a;
        wa.seed = s;
        wa.worker_run = true;
        wa.seed_out_dir = out_dir + "/seed_" + std::to_string(s);
        wa.worker_json_out = wa.seed_out_dir + "/summary.json";
        printf("[goexplore_prog] launching seed=%d -> %s\n", s, wa.seed_out_dir.c_str());
        fflush(stdout);
        if (seeds.size() == 1) {
            run_prog_worker(wa);
        } else {
            // Isolate multi-seed GPU memory by spawning self --worker-run
            std::vector<std::string> cmd = {g_self_exe, "train-prog", "--worker-run"};
            for (int i = 0; i < argc; i++) {
                std::string k = argv[i];
                if (k == "--seed" || k == "--seeds") { i++; continue; }
                cmd.push_back(k);
            }
            cmd.push_back("--seed"); cmd.push_back(std::to_string(s));
            cmd.push_back("--seed-out-dir"); cmd.push_back(wa.seed_out_dir);
            cmd.push_back("--worker-json-out"); cmd.push_back(wa.worker_json_out);
            int rc = run_subproc(cmd);
            if (rc != 0) return rc;
        }
        results.push_back(read_file_text(wa.worker_json_out));
    }

    std::string agg_path = out_dir + "/summary.json";
    std::ofstream af(agg_path);
    af << "{\"seeds\":[";
    for (size_t i = 0; i < seeds.size(); i++) af << (i ? "," : "") << seeds[i];
    af << "],\"results\":[";
    for (size_t i = 0; i < results.size(); i++) af << (i ? "," : "") << (results[i].empty() ? "null" : trim(results[i]));
    af << "]}\n";
    printf("[goexplore_prog] finished %zu seed(s); summary: %s\n", seeds.size(), agg_path.c_str());
    return 0;
}

// ============================================================================
// Subcommand: train-boss (replaces csrc/nn/scripts/train_boss.py)
// ============================================================================

static std::vector<int> parse_hp_schedule(const std::string& s) {
    std::vector<int> hps;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ':')) {
        std::string t = trim(item);
        if (!t.empty()) hps.push_back(std::stoi(t));
    }
    if (hps.empty() || hps.back() != 100) {
        throw std::runtime_error("Invalid --hp-schedule (must be increasing and end at 100): " + s);
    }
    for (size_t i = 0; i < hps.size(); i++) {
        if (hps[i] < 1 || hps[i] > 100) throw std::runtime_error("HP schedule out of [1,100]");
        if (i > 0 && hps[i] <= hps[i - 1]) throw std::runtime_error("HP schedule must be strictly increasing");
    }
    return hps;
}

static int cmd_train_boss(int argc, char** argv) {
    std::string config = "configs/boss_eoc.cfg";
    std::string device = "cuda:0";
    std::string out_dir = g_repo_root + "/out/train/boss";
    std::string train_file, holdout_file, init_weights, hp_schedule;
    int seed = 42, eval_seed = 1234, num_envs = -1, buffers = -1, max_steps = -1, boss_type = -1;
    long long total_timesteps = -1, eval_every_steps = 5000000;
    int eval_episodes = 32, eval_num_envs = 16, ratchet_window = 20;
    double ratchet_kill_rate = 0.5, lr = -1.0, ent_coef = -1.0, ref_kl_coef = -1.0;
    bool no_zero_obs_eval = false;

    for (int i = 0; i < argc; i++) {
        std::string a = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(std::string("Missing value for ") + name);
            return argv[++i];
        };
        if (a == "--config") config = need("--config");
        else if (a == "--device") device = need("--device");
        else if (a == "--out-dir") out_dir = need("--out-dir");
        else if (a == "--seed") seed = std::stoi(need("--seed"));
        else if (a == "--eval-seed") eval_seed = std::stoi(need("--eval-seed"));
        else if (a == "--total-timesteps") total_timesteps = std::stoll(need("--total-timesteps"));
        else if (a == "--num-envs") num_envs = std::stoi(need("--num-envs"));
        else if (a == "--buffers") buffers = std::stoi(need("--buffers"));
        else if (a == "--max-steps") max_steps = std::stoi(need("--max-steps"));
        else if (a == "--boss-type") boss_type = std::stoi(need("--boss-type"));
        else if (a == "--hp-schedule") hp_schedule = need("--hp-schedule");
        else if (a == "--ratchet-kill-rate") ratchet_kill_rate = std::stod(need("--ratchet-kill-rate"));
        else if (a == "--ratchet-window") ratchet_window = std::stoi(need("--ratchet-window"));
        else if (a == "--train-file") train_file = need("--train-file");
        else if (a == "--holdout-file") holdout_file = need("--holdout-file");
        else if (a == "--eval-every-steps") eval_every_steps = std::stoll(need("--eval-every-steps"));
        else if (a == "--eval-episodes") eval_episodes = std::stoi(need("--eval-episodes"));
        else if (a == "--eval-num-envs") eval_num_envs = std::stoi(need("--eval-num-envs"));
        else if (a == "--no-zero-obs-eval") no_zero_obs_eval = true;
        else if (a == "--init-weights") init_weights = need("--init-weights");
        else if (a == "--lr") lr = std::stod(need("--lr"));
        else if (a == "--ent-coef") ent_coef = std::stod(need("--ent-coef"));
        else if (a == "--ref-kl-coef") ref_kl_coef = std::stod(need("--ref-kl-coef"));
        else if (a == "-h" || a == "--help") {
            printf("usage: luminite_nn train-boss --config CFG [--total-timesteps N] [--out-dir DIR] [--boss-type N] [--hp-schedule 100]\n");
            return 0;
        } else {
            throw std::runtime_error("Unknown option for train-boss: " + a);
        }
    }

    ConfigMap raw_cfg = load_config(config, g_repo_root);
    if (boss_type < 0) boss_type = get_int(raw_cfg, "env", "boss_type", 50);
    if (total_timesteps <= 0) total_timesteps = get_i64(raw_cfg, "train", "total_timesteps", 100000000LL);
    if (hp_schedule.empty()) hp_schedule = raw_cfg.get_str("boss", "hp_schedule", "100");
    std::vector<int> hps = parse_hp_schedule(hp_schedule);

    mkdir_p(out_dir);
    std::string traj_path = out_dir + "/trajectory.jsonl";
    std::string latest_ckpt = out_dir + "/latest.bin";
    std::string ratchet_ckpt = out_dir + "/ratchet.bin";
    std::string best_ckpt = out_dir + "/best_holdout.bin";
    std::string eval_json = out_dir + "/holdout_eval.json";
    std::string zero_json = out_dir + "/holdout_zero_obs.json";
    std::string best_trace = out_dir + "/best_holdout_trace.json";
    std::string resolved_cfg = resolve_config_path(config, g_repo_root);
    std::string resolved_holdout = !holdout_file.empty() ? resolve_data_path(holdout_file, g_repo_root)
                                                         : raw_cfg.get_str("env", "holdout_file", "");
    int eval_ms = (max_steps > 0) ? max_steps
                                  : get_int(raw_cfg, "eval", "max_steps",
                                            get_int(raw_cfg, "env", "max_steps", 2400));

    auto run_boss_eval = [&](const std::string& ckpt, const std::string& jout, int zero_obs, const std::string& trace_out) {
        std::vector<std::string> cmd = {
            g_self_exe, "eval",
            "--checkpoint", ckpt,
            "--config", resolved_cfg,
            "--scenarios-file", resolved_holdout,
            "--env-mode", "2",
            "--boss-type", std::to_string(boss_type),
            "--client", "1",
            "--zero-obs", std::to_string(zero_obs),
            "--num-envs", std::to_string(eval_num_envs),
            "--episodes", std::to_string(eval_episodes),
            "--max-steps", std::to_string(eval_ms),
            "--device", device,
            "--seed", std::to_string(eval_seed),
            "--json-out", jout
        };
        if (!trace_out.empty()) {
            cmd.push_back("--record-best-trace");
            cmd.push_back(trace_out);
        }
        int rc = run_subproc(cmd);
        if (rc != 0) throw std::runtime_error("boss holdout eval failed with rc=" + std::to_string(rc));
        return read_file_text(jout);
    };

    size_t hp_idx = 0;
    long long steps_total = 0;
    bool has_best = false;
    double best_kill = -1.0, best_dmg = -1.0, best_ret = -std::numeric_limits<double>::infinity();
    std::string best_eval_json = "null", last_eval_json = "null", zero_eval_json = "null";
    long long next_eval_step = (eval_every_steps > 0) ? eval_every_steps : total_timesteps;
    std::deque<double> kill_window;
    int epoch = 0;
    double t_start = wall_clock();

    std::ofstream jf(traj_path);
    while (steps_total < total_timesteps) {
        int hp = hps[hp_idx];
        ConfigMap cfg = raw_cfg;
        cfg.set("base", "env_name", "luminite");
        cfg.set_i64("base", "rank", 0);
        cfg.set_i64("base", "world_size", 1);
        cfg.set_i64("base", "gpu_id", 0);
        cfg.set_i64("base", "profile", 0);
        cfg.set_i64("base", "reset_state", 0);
        if (!cfg.has("base", "cudagraphs")) cfg.set_i64("base", "cudagraphs", 2);

        if (num_envs > 0) cfg.set_i64("vec", "total_agents", num_envs);
        if (buffers > 0) cfg.set_i64("vec", "num_buffers", buffers);
        int ne = get_int(cfg, "vec", "total_agents", 128);

        cfg.set_i64("env", "sim_backend", 1);
        cfg.set_i64("env", "eval_mode", 0);
        cfg.set_i64("env", "env_mode", 2);
        cfg.set_i64("env", "zero_obs", 0);
        cfg.set_num("env", "goexplore_p", 0.0);
        cfg.set("env", "recycle_path", "");
        cfg.set_i64("env", "boss_type", boss_type);
        cfg.set_i64("env", "boss_hp_pct", hp);
        cfg.set_i64("env", "seed", seed);
        if (!train_file.empty()) cfg.set("env", "scenarios_file", resolve_data_path(train_file, g_repo_root));
        if (max_steps > 0) cfg.set_i64("env", "max_steps", max_steps);

        if (lr >= 0.0) cfg.set_num("train", "learning_rate", lr);
        if (ent_coef >= 0.0) cfg.set_num("train", "ent_coef", ent_coef);
        if (ref_kl_coef >= 0.0) cfg.set_num("train", "ref_kl_coef", ref_kl_coef);
        long long rem = total_timesteps - steps_total;
        cfg.set_i64("train", "total_timesteps", rem);
        int horizon = get_int(cfg, "train", "horizon", 256);
        if (rem < (long long)ne * horizon) {
            horizon = std::max(32, std::min(horizon, (int)(rem / std::max(1, ne))));
            cfg.set_i64("train", "horizon", horizon);
        }
        int mb = get_int(cfg, "train", "minibatch_size", 12288);
        if (mb > horizon * ne || (mb % horizon) != 0) {
            int mult = std::min(ne, std::max(1, mb / std::max(1, horizon)));
            cfg.set_i64("train", "minibatch_size", horizon * mult);
        }

        auto pufferl = native_create_pufferl(cfg);
        bool ratchet = false;
        printf("[boss] phase hp=%d%% boss_type=%d from step %lld\n", hp, boss_type, steps_total);
        fflush(stdout);
        try {
            if (!init_weights.empty()) {
                native_load_weights(*pufferl, init_weights);
                snapshot_ref_anchor_impl(*pufferl);
            }
            native_rollouts(*pufferl);
            train_impl(*pufferl);
            (void)native_log(*pufferl);
            long long steps0 = pufferl->global_step;
            long long cur_total = steps_total;

            while (cur_total < total_timesteps) {
                double ep_t0 = wall_clock();
                native_rollouts(*pufferl);
                train_impl(*pufferl);
                LogSnapshot lg = native_log(*pufferl);
                epoch++;
                cur_total = steps_total + (pufferl->global_step - steps0);
                double wall_s = wall_clock() - t_start;
                double sps = (wall_s > 0.0) ? ((double)cur_total / wall_s) : 0.0;
                double bk = lg.env.count("boss_kill") ? lg.env["boss_kill"] : 0.0;
                if (lg.env.count("boss_kill") && std::isfinite(bk)) {
                    kill_window.push_back(bk);
                    if ((int)kill_window.size() > std::max(1, ratchet_window)) kill_window.pop_front();
                }

                std::ostringstream rec;
                rec << "{\"boss_hp_pct\":" << hp
                    << ",\"boss_kill\":" << bk
                    << ",\"epoch\":" << epoch
                    << ",\"epoch_s\":" << (wall_clock() - ep_t0)
                    << ",\"sps\":" << sps
                    << ",\"steps\":" << cur_total
                    << ",\"train_return\":" << (lg.env.count("episode_return") ? lg.env["episode_return"] : 0.0)
                    << ",\"wall_s\":" << wall_s;

                bool is_final = (cur_total >= total_timesteps);
                if (cur_total >= next_eval_step || is_final) {
                    native_save_weights(*pufferl, latest_ckpt);
                    std::string hj = run_boss_eval(latest_ckpt, eval_json, 0, "");
                    last_eval_json = hj;
                    rec << ",\"holdout\":" << hj;
                    if (!no_zero_obs_eval) {
                        zero_eval_json = run_boss_eval(latest_ckpt, zero_json, 1, "");
                        rec << ",\"holdout_zero_obs\":" << zero_eval_json;
                    }
                    double hk = 0.0, hd = 0.0, hr = -std::numeric_limits<double>::infinity();
                    extract_json_number(hj, "boss_kill", hk);
                    extract_json_number(hj, "boss_dmg", hd);
                    extract_json_number(hj, "mean_return", hr);
                    bool better = !has_best || (hk > best_kill) ||
                                  (hk == best_kill && hd > best_dmg) ||
                                  (hk == best_kill && hd == best_dmg && hr > best_ret);
                    if (better) {
                        has_best = true;
                        best_kill = hk; best_dmg = hd; best_ret = hr;
                        best_eval_json = hj;
                        native_save_weights(*pufferl, best_ckpt);
                        (void)run_boss_eval(best_ckpt, out_dir + "/best_trace_eval.json", 0, best_trace);
                        rec << ",\"new_best\":true";
                    }
                    while (next_eval_step <= cur_total) next_eval_step += std::max(1LL, eval_every_steps);
                }

                if (hp_idx + 1 < hps.size() && (int)kill_window.size() == std::max(1, ratchet_window)) {
                    double avg_k = std::accumulate(kill_window.begin(), kill_window.end(), 0.0) / (double)kill_window.size();
                    if (avg_k >= ratchet_kill_rate) {
                        rec << ",\"ratchet\":{\"from_hp\":" << hp << ",\"to_hp\":" << hps[hp_idx + 1] << "}";
                        ratchet = true;
                    }
                }
                rec << "}\n";
                jf << rec.str();
                jf.flush();
                if (ratchet) {
                    native_save_weights(*pufferl, ratchet_ckpt);
                    break;
                }
            }
            steps_total = cur_total;
        } catch (...) {
            close_impl(*pufferl);
            throw;
        }
        close_impl(*pufferl);
        if (ratchet) {
            hp_idx++;
            init_weights = ratchet_ckpt;
            kill_window.clear();
            printf("[boss] ratchet -> hp=%d%% at step %lld\n", hps[hp_idx], steps_total);
            fflush(stdout);
        } else {
            break;
        }
    }

    std::ofstream sf(out_dir + "/summary.json");
    sf << "{\"best_checkpoint\":" << json_escape(file_exists(best_ckpt) ? best_ckpt : latest_ckpt)
       << ",\"best_holdout\":" << best_eval_json
       << ",\"best_trace\":" << json_escape(file_exists(best_trace) ? best_trace : "")
       << ",\"final_boss_hp_pct\":" << hps[hp_idx]
       << ",\"last_holdout\":" << last_eval_json
       << ",\"last_holdout_zero_obs\":" << zero_eval_json
       << ",\"steps\":" << steps_total
       << ",\"trajectory_jsonl\":" << json_escape(traj_path) << "}\n";
    printf("{\"steps\":%lld,\"final_boss_hp_pct\":%d,\"best_checkpoint\":%s}\n",
           steps_total, hps[hp_idx], json_escape(file_exists(best_ckpt) ? best_ckpt : latest_ckpt).c_str());
    return 0;
}

// ============================================================================
// Main entry point
// ============================================================================

static void print_usage() {
    printf("luminite_nn - Standalone native C++/CUDA RL, BC, Eval, and DAgger runner (zero Python)\n\n"
           "Usage:\n"
           "  luminite_nn <subcommand> [options]\n\n"
           "Subcommands:\n"
           "  train-prog   Progression RL + Go-Explore trainer\n"
           "  train-boss   Boss gauntlet RL trainer with reverse-HP curriculum\n"
           "  eval         Strict full-fidelity unseen-holdout evaluator (+ LTR1 trace JSON)\n"
           "  bc           Native C/CUDA offline behavioral cloning (LBC1)\n"
           "  dagger       Online DAgger LBC1 trajectory collector\n");
}

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 2;
    }
    std::string cmd = argv[1];
    if (cmd == "-h" || cmd == "--help" || cmd == "help") {
        print_usage();
        return 0;
    }

    // Must run before any CUDA runtime call
    apply_early_device(argc - 1, argv + 1);

    char exe_buf[4096];
    ssize_t n = readlink("/proc/self/exe", exe_buf, sizeof(exe_buf) - 1);
    if (n > 0) {
        exe_buf[n] = '\0';
        g_self_exe = exe_buf;
    } else {
        g_self_exe = abs_path_str(argv[0]);
    }
    g_repo_root = find_repo_root(argv[0]);

    try {
        if (cmd == "train-prog") return cmd_train_prog(argc - 2, argv + 2);
        if (cmd == "train-boss") return cmd_train_boss(argc - 2, argv + 2);
        if (cmd == "eval")       return cmd_eval(argc - 2, argv + 2);
        if (cmd == "bc")         return cmd_bc(argc - 2, argv + 2);
        if (cmd == "dagger")     return cmd_dagger(argc - 2, argv + 2);
        fprintf(stderr, "luminite_nn: unknown subcommand '%s'\n", cmd.c_str());
        print_usage();
        return 2;
    } catch (const std::exception& e) {
        fprintf(stderr, "luminite_nn error: %s\n", e.what());
        return 1;
    }
}
