// nn_config.hpp - Flat key=value .cfg/.ini parser, path resolver, and HypersT/Dict builder.
// Zero Python, zero PyYAML, zero pybind11.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace lnn {

struct ConfigMap {
    // section -> (key -> raw value string)
    std::map<std::string, std::map<std::string, std::string>> sec;

    bool has(const std::string& s, const std::string& k) const {
        auto it = sec.find(s);
        if (it == sec.end()) return false;
        return it->second.find(k) != it->second.end();
    }

    std::string get_str(const std::string& s, const std::string& k, const std::string& def = "") const {
        auto it = sec.find(s);
        if (it == sec.end()) return def;
        auto jt = it->second.find(k);
        if (jt == it->second.end()) return def;
        return jt->second;
    }

    void set(const std::string& s, const std::string& k, const std::string& v) {
        sec[s][k] = v;
    }

    void set_num(const std::string& s, const std::string& k, double v) {
        char buf[64];
        if (std::floor(v) == v && std::fabs(v) < 1e15) {
            snprintf(buf, sizeof(buf), "%.0f", v);
        } else {
            snprintf(buf, sizeof(buf), "%.12g", v);
        }
        sec[s][k] = buf;
    }

    void set_i64(const std::string& s, const std::string& k, long long v) {
        sec[s][k] = std::to_string(v);
    }

    void erase(const std::string& s, const std::string& k) {
        auto it = sec.find(s);
        if (it != sec.end()) it->second.erase(k);
    }
};

static inline std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace((unsigned char)s[a])) a++;
    size_t b = s.size();
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

static inline std::string unquote(const std::string& raw) {
    std::string s = trim(raw);
    if (s.size() >= 2 &&
        ((s.front() == '\'' && s.back() == '\'') || (s.front() == '"' && s.back() == '"'))) {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

static inline bool parse_number(const std::string& raw, double& out) {
    std::string s = trim(raw);
    if (s.empty()) return false;
    std::string lower = s;
    for (char& c : lower) c = (char)std::tolower((unsigned char)c);
    if (lower == "true")  { out = 1.0; return true; }
    if (lower == "false") { out = 0.0; return true; }
    if (lower == "none")  return false;
    // Strip numeric underscores like 10_000_000
    std::string clean;
    clean.reserve(s.size());
    for (char c : s) {
        if (c != '_') clean.push_back(c);
    }
    if (clean.empty()) return false;
    char* end = nullptr;
    double v = std::strtod(clean.c_str(), &end);
    if (end == clean.c_str() || *end != '\0') return false;
    out = v;
    return true;
}

static inline double get_double(const ConfigMap& cfg, const std::string& s, const std::string& k, double def) {
    if (!cfg.has(s, k)) return def;
    double v = def;
    if (parse_number(cfg.get_str(s, k), v)) return v;
    return def;
}

static inline double get_double_req(const ConfigMap& cfg, const std::string& s, const std::string& k) {
    if (!cfg.has(s, k)) {
        throw std::runtime_error("Missing config key: [" + s + "] " + k);
    }
    double v = 0.0;
    if (!parse_number(cfg.get_str(s, k), v)) {
        throw std::runtime_error("Invalid numeric config key: [" + s + "] " + k + " = " + cfg.get_str(s, k));
    }
    return v;
}

static inline long long get_i64(const ConfigMap& cfg, const std::string& s, const std::string& k, long long def) {
    return (long long)std::llround(get_double(cfg, s, k, (double)def));
}

static inline int get_int(const ConfigMap& cfg, const std::string& s, const std::string& k, int def) {
    return (int)std::llround(get_double(cfg, s, k, (double)def));
}

static inline bool file_exists(const std::string& p) {
    struct stat st;
    return !p.empty() && stat(p.c_str(), &st) == 0;
}

static inline bool dir_exists(const std::string& p) {
    struct stat st;
    return !p.empty() && stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static inline void mkdir_p(const std::string& path) {
    if (path.empty()) return;
    std::string cur;
    for (size_t i = 0; i < path.size(); i++) {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1) {
            mkdir(cur.c_str(), 0755);
        }
    }
    mkdir(cur.c_str(), 0755);
}

static inline std::string dirname_of(const std::string& p) {
    size_t pos = p.find_last_of('/');
    if (pos == std::string::npos) return ".";
    if (pos == 0) return "/";
    return p.substr(0, pos);
}

static inline std::string abs_path_str(const std::string& p) {
    if (p.empty()) return "";
    char resolved[4096];
    if (realpath(p.c_str(), resolved)) return std::string(resolved);
    if (p[0] == '/') return p;
    char cwd[4096];
    if (getcwd(cwd, sizeof(cwd))) {
        return std::string(cwd) + "/" + p;
    }
    return p;
}

static inline std::string find_repo_root(const char* argv0) {
    // Check LUMINITE_ROOT env first
    if (const char* e = getenv("LUMINITE_ROOT"); e && *e && dir_exists(std::string(e) + "/csrc")) {
        return abs_path_str(e);
    }
    // Try /proc/self/exe then argv0
    char exe[4096];
    std::string start;
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        exe[n] = '\0';
        start = dirname_of(exe);
    } else if (argv0 && *argv0) {
        start = dirname_of(abs_path_str(argv0));
    } else {
        char cwd[4096];
        start = getcwd(cwd, sizeof(cwd)) ? std::string(cwd) : ".";
    }
    std::string cur = start;
    for (int depth = 0; depth < 8; depth++) {
        if (file_exists(cur + "/csrc/nn/config/default.ini") && file_exists(cur + "/Makefile")) {
            return cur;
        }
        std::string par = dirname_of(cur);
        if (par == cur) break;
        cur = par;
    }
    char cwd[4096];
    if (getcwd(cwd, sizeof(cwd))) return std::string(cwd);
    return ".";
}

static inline std::string resolve_data_path(const std::string& path_str, const std::string& repo_root) {
    if (path_str.empty()) return "";
    std::string expanded = path_str;
    if (expanded[0] == '~' && (expanded.size() == 1 || expanded[1] == '/')) {
        const char* home = getenv("HOME");
        if (home) expanded = std::string(home) + expanded.substr(1);
    }
    if (expanded[0] == '/') return expanded;

    std::vector<std::string> cands;
    cands.push_back(repo_root + "/" + expanded);
    std::string rel_no_out = (expanded.rfind("out/", 0) == 0) ? expanded.substr(4) : expanded;

    if (const char* env_root = getenv("LUMINITE_DATA_ROOT"); env_root && *env_root) {
        cands.push_back(std::string(env_root) + "/" + expanded);
        cands.push_back(std::string(env_root) + "/" + rel_no_out);
    }
    if (rel_no_out.rfind("worldbank/", 0) == 0 || rel_no_out.rfind("bossbank/", 0) == 0) {
        cands.push_back("/data/luminite_runs/" + rel_no_out);
    }
    for (const auto& c : cands) {
        if (file_exists(c)) return abs_path_str(c);
    }
    return abs_path_str(cands[0]);
}

static inline void parse_ini_into(const std::string& path, ConfigMap& out) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("Config file not found: " + path);
    }
    std::string cur_sec;
    std::string line;
    while (std::getline(in, line)) {
        // Strip inline comments starting with # or ; (outside quotes)
        bool in_sq = false, in_dq = false;
        for (size_t i = 0; i < line.size(); i++) {
            char c = line[i];
            if (c == '\'' && !in_dq) in_sq = !in_sq;
            else if (c == '"' && !in_sq) in_dq = !in_dq;
            else if (!in_sq && !in_dq && (c == '#' || c == ';')) {
                line.resize(i);
                break;
            }
        }
        std::string t = trim(line);
        if (t.empty()) continue;
        if (t.front() == '[' && t.back() == ']') {
            cur_sec = trim(t.substr(1, t.size() - 2));
            continue;
        }
        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(t.substr(0, eq));
        std::string val = unquote(t.substr(eq + 1));
        out.sec[cur_sec][key] = val;
    }
}

static inline std::string resolve_config_path(const std::string& cfg_arg, const std::string& repo_root) {
    if (cfg_arg.empty()) throw std::runtime_error("Empty config path");
    std::vector<std::string> cands;
    if (cfg_arg[0] == '/') {
        cands.push_back(cfg_arg);
    } else {
        cands.push_back(repo_root + "/" + cfg_arg);
        cands.push_back(repo_root + "/csrc/nn/" + cfg_arg);
        cands.push_back(cfg_arg);
    }
    for (const auto& c : cands) {
        if (file_exists(c)) return c;
        // Fallback .yaml/.yml -> .cfg
        if (c.size() > 5 && c.substr(c.size() - 5) == ".yaml") {
            std::string alt = c.substr(0, c.size() - 5) + ".cfg";
            if (file_exists(alt)) return alt;
        }
        if (c.size() > 4 && c.substr(c.size() - 4) == ".yml") {
            std::string alt = c.substr(0, c.size() - 4) + ".cfg";
            if (file_exists(alt)) return alt;
        }
    }
    throw std::runtime_error("Config file not found: " + cfg_arg);
}

static inline ConfigMap load_config(const std::string& cfg_path_arg, const std::string& repo_root) {
    ConfigMap cfg;
    std::string def_ini = repo_root + "/csrc/nn/config/default.ini";
    if (file_exists(def_ini)) {
        parse_ini_into(def_ini, cfg);
    }
    std::string resolved = resolve_config_path(cfg_path_arg, repo_root);
    parse_ini_into(resolved, cfg);

    // Resolve data path keys inside [env]
    static const char* kPathKeys[] = {"scenarios_file", "holdout_file", "scenario", "tick_env"};
    for (const char* pk : kPathKeys) {
        std::string v = cfg.get_str("env", pk, "");
        if (!v.empty()) {
            cfg.set("env", pk, resolve_data_path(v, repo_root));
        }
    }
    return cfg;
}

static inline void validate_luminite_eval_cfg(const ConfigMap& cfg) {
    int eval_mode = get_int(cfg, "env", "eval_mode", 0);
    if (!eval_mode) return;
    int lr = get_int(cfg, "env", "liquid_radius", 0);
    int sd = get_int(cfg, "env", "skip_dust", 0);
    int sdir = get_int(cfg, "env", "skip_dirty", 0);
    int sl = get_int(cfg, "env", "skip_light", 0);
    double gp = get_double(cfg, "env", "goexplore_p", 0.0);
    if (lr != 0 || sd != 0 || sdir != 0 || sl != 0 || gp != 0.0) {
        throw std::runtime_error(
            "eval_mode=1 forbids fast-path relaxations (liquid_radius, skip_dust, skip_dirty, skip_light, goexplore_p)");
    }
}

static inline Dict* section_to_c_dict(const ConfigMap& cfg, const std::string& sec_name,
                                      const std::vector<std::string>& skip_keys = {}) {
    auto it = cfg.sec.find(sec_name);
    size_t sz = (it != cfg.sec.end()) ? it->second.size() : 0;
    Dict* d = create_dict((int)sz + 4);
    if (it == cfg.sec.end()) return d;
    for (const auto& kv : it->second) {
        if (std::find(skip_keys.begin(), skip_keys.end(), kv.first) != skip_keys.end()) continue;
        double num = 0.0;
        if (parse_number(kv.second, num)) {
            dict_set(d, strdup(kv.first.c_str()), num);
        } else {
            dict_set_ptr(d, strdup(kv.first.c_str()), strdup(kv.second.c_str()));
        }
    }
    return d;
}

static inline HypersT build_hypers(const ConfigMap& cfg) {
    HypersT h = {};
    h.total_agents = (int)get_double_req(cfg, "vec", "total_agents");
    h.num_buffers  = (int)get_double_req(cfg, "vec", "num_buffers");
    h.num_threads  = (int)get_double_req(cfg, "vec", "num_threads");
    h.horizon      = (int)get_double_req(cfg, "train", "horizon");

    h.hidden_size  = (int)get_double_req(cfg, "policy", "hidden_size");
    h.num_layers   = (int)get_double_req(cfg, "policy", "num_layers");

    h.lr           = (float)get_double_req(cfg, "train", "learning_rate");
    h.min_lr_ratio = (float)get_double_req(cfg, "train", "min_lr_ratio");
    h.anneal_lr    = (int)get_double_req(cfg, "train", "anneal_lr");

    h.momentum     = (float)get_double_req(cfg, "train", "momentum");

    h.minibatch_size  = (int)get_double_req(cfg, "train", "minibatch_size");
    h.replay_ratio    = (float)get_double_req(cfg, "train", "replay_ratio");
    h.total_timesteps = (long)get_double_req(cfg, "train", "total_timesteps");
    h.max_grad_norm   = (float)get_double_req(cfg, "train", "max_grad_norm");

    h.clip_coef          = (float)get_double_req(cfg, "train", "clip_coef");
    h.vf_clip_coef       = (float)get_double_req(cfg, "train", "vf_clip_coef");
    h.vf_coef            = (float)get_double_req(cfg, "train", "vf_coef");
    h.ent_coef           = (float)get_double_req(cfg, "train", "ent_coef");
    h.min_ent_coef_ratio = (float)get_double_req(cfg, "train", "min_ent_coef_ratio");
    h.anneal_ent_coef    = (int)get_double_req(cfg, "train", "anneal_ent_coef");
    h.ent_target         = (float)get_double(cfg, "train", "ent_target", 0.0);
    h.ent_min            = (float)get_double(cfg, "train", "ent_min", 1e-4);
    h.ent_max            = (float)get_double(cfg, "train", "ent_max", 0.1);
    h.ent_alpha          = (float)get_double(cfg, "train", "ent_alpha", 0.2);
    h.ent_gain           = (float)get_double(cfg, "train", "ent_gain", 0.5);

    h.gamma      = (float)get_double_req(cfg, "train", "gamma");
    h.gae_lambda = (float)get_double_req(cfg, "train", "gae_lambda");

    h.vtrace_rho_clip = (float)get_double_req(cfg, "train", "vtrace_rho_clip");
    h.vtrace_c_clip   = (float)get_double_req(cfg, "train", "vtrace_c_clip");

    h.prio_alpha       = (float)get_double_req(cfg, "train", "prio_alpha");
    h.prio_beta0       = (float)get_double_req(cfg, "train", "prio_beta0");
    h.anneal_prio_beta = (int)get_double_req(cfg, "train", "anneal_prio_beta");

    h.state_buffer_size         = (int)get_double_req(cfg, "train", "state_buffer_size");
    h.cl_frac                   = (float)get_double_req(cfg, "train", "cl_frac");
    h.anneal_cl                 = (int)get_double_req(cfg, "train", "anneal_cl");
    h.warmup_states             = (int)get_double_req(cfg, "train", "warmup_states");
    h.state_checkpoint_interval = (int)get_double_req(cfg, "train", "state_checkpoint_interval");
    h.explore_alpha             = (float)get_double_req(cfg, "train", "explore_alpha");
    h.explore_beta              = (float)get_double_req(cfg, "train", "explore_beta");
    h.explore_decay             = (float)get_double_req(cfg, "train", "explore_decay");

    h.reset_state     = (int)get_double(cfg, "base", "reset_state", 0.0);
    h.carry_state     = (bool)(get_int(cfg, "train", "carry_state", 0) != 0);
    h.critic_obs_size = get_int(cfg, "train", "critic_obs_size", 0);
    if (h.critic_obs_size == 0) {
        h.critic_obs_size = get_int(cfg, "env", "critic_obs_size", 0);
    }
    h.detach_critic        = get_int(cfg, "train", "detach_critic", 0);
    h.reward_clip          = (float)get_double(cfg, "train", "reward_clip", 1.0);
    h.ref_kl_coef          = (float)get_double(cfg, "train", "ref_kl_coef", 0.0);
    h.ref_kl_end           = (float)get_double(cfg, "train", "ref_kl_end", 0.0);
    h.ref_kl_anneal_steps  = (long)get_i64(cfg, "train", "ref_kl_anneal_steps", 0);
    h.critic_warmup_epochs = get_int(cfg, "train", "critic_warmup_epochs", 0);

    h.cudagraphs = get_int(cfg, "base", "cudagraphs", 10);
    h.profile    = get_int(cfg, "base", "profile", 0);
    h.rank       = get_int(cfg, "base", "rank", 0);
    h.world_size = get_int(cfg, "base", "world_size", 1);
    h.gpu_id     = get_int(cfg, "base", "gpu_id", 0);
    h.nccl_id    = "";
    h.seed       = get_int(cfg, "base", "seed", 73);
    return h;
}

static inline std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back((char)c);
                }
        }
    }
    out.push_back('"');
    return out;
}

}  // namespace lnn
