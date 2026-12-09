// bindings.cpp - Python bindings for pufferlib (torch-free)

#ifdef ENV_BINDING_SRC
#include ENV_BINDING_SRC
#endif

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/numpy.h>
#include <vector>
#include "pufferlib.cu"

#define _PUFFER_STRINGIFY(x) #x
#define PUFFER_STRINGIFY(x) _PUFFER_STRINGIFY(x)

namespace py = pybind11;

// Wrapper functions for Python bindings
pybind11::dict puf_log(pybind11::object pufferl_obj) {
    auto& pufferl = pufferl_obj.cast<PuffeRL&>();
    pybind11::dict result;

    // Summary
    int gpus = pufferl.hypers.world_size;
    long global_step = pufferl.global_step;
    long epoch = pufferl.epoch;
    double now = wall_clock();
    double dt = now - pufferl.last_log_time;
    long sps = dt > 0 ? (long)((global_step - pufferl.last_log_step) / dt) : 0;
    pufferl.last_log_time = now;
    pufferl.last_log_step = global_step;

    result["SPS"] = sps * gpus;
    result["agent_steps"] = global_step * gpus;
    result["uptime"] = now - pufferl.start_time;
    result["epoch"] = epoch;

    // Environment stats
    pybind11::dict env_dict;
    Dict* env_out = log_environments_impl(pufferl);
    for (int i = 0; i < env_out->size; i++) {
        env_dict[env_out->items[i].key] = env_out->items[i].value;
    }
    result["env"] = env_dict;

    // Losses
    pybind11::dict losses_dict;
    float losses_host[NUM_LOSSES];
    cudaMemcpy(losses_host, pufferl.losses_puf.data, sizeof(losses_host), cudaMemcpyDeviceToHost);
    float n = losses_host[LOSS_N];
    if (n > 0) {
        float inv_n = 1.0f / n;
        losses_dict["policy"] = losses_host[LOSS_PG] * inv_n;
        losses_dict["value"] = losses_host[LOSS_VF] * inv_n;
        losses_dict["entropy"] = losses_host[LOSS_ENT] * inv_n;
        losses_dict["total"] = losses_host[LOSS_TOTAL] * inv_n;
        losses_dict["old_kl"] = losses_host[LOSS_OLD_APPROX_KL] * inv_n;
        losses_dict["kl"] = losses_host[LOSS_APPROX_KL] * inv_n;
        losses_dict["clipfrac"] = losses_host[LOSS_CLIPFRAC] * inv_n;
        losses_dict["ref_kl"] = losses_host[LOSS_REF_KL] * inv_n;
    }
    losses_dict["explained_variance"] = pufferl.last_explained_variance;
    losses_dict["ent_coef_eff"] = pufferl.ent_ema_enabled ? pufferl.ent_coef_eff : pufferl.last_ent_coef;
    if (pufferl.ent_ema_enabled) {
        losses_dict["ent_ema"] = pufferl.ent_ema;
    }
    cudaMemset(pufferl.losses_puf.data, 0, numel(pufferl.losses_puf.shape) * sizeof(float));
    result["loss"] = losses_dict;

    // Profile
    pybind11::dict perf_dict;
    float train_total = 0;
    for (int i = 0; i < NUM_PROF; i++) {
        float sec = pufferl.profile.accum[i] / 1000.0f;
        perf_dict[PROF_NAMES[i]] = sec;
        if (i >= PROF_TRAIN_MISC) train_total += sec;
    }
    perf_dict["train"] = train_total;
    memset(pufferl.profile.accum, 0, sizeof(pufferl.profile.accum));
    result["perf"] = perf_dict;

    // Utilization
    pybind11::dict util_dict;
    nvmlUtilization_t util;
    nvmlDeviceGetUtilizationRates(pufferl.nvml_device, &util);
    util_dict["gpu_percent"] = (float)util.gpu;

    nvmlMemory_t mem;
    nvmlDeviceGetMemoryInfo(pufferl.nvml_device, &mem);
    util_dict["gpu_mem"] = 100.0f * (float)mem.used / (float)mem.total;

    size_t cuda_free, cuda_total;
    cudaMemGetInfo(&cuda_free, &cuda_total);
    util_dict["vram_used_gb"] = (float)(cuda_total - cuda_free) / (1024.0f * 1024.0f * 1024.0f);
    util_dict["vram_total_gb"] = (float)cuda_total / (1024.0f * 1024.0f * 1024.0f);

    long rss_kb = 0;
    FILE* f = fopen("/proc/self/status", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            if (sscanf(line, "VmRSS: %ld", &rss_kb) == 1) break;
        }
        fclose(f);
    }
    util_dict["cpu_mem_gb"] = (float)rss_kb / (1024.0f * 1024.0f);
    result["util"] = util_dict;

    return result;
}

pybind11::dict puf_eval_log(pybind11::object pufferl_obj) {
    auto& pufferl = pufferl_obj.cast<PuffeRL&>();
    pybind11::dict result;

    double now = wall_clock();
    pufferl.last_log_time = now;
    pufferl.last_log_step = pufferl.global_step;
 
    pybind11::dict env_dict;
    // Capacity 64 to fit chess's per-bank hist_score_bank/hist_n_bank entries
    // (16 keys across 8 banks) on top of base env-log fields.
    Dict* env_out = create_dict(64);
    static_vec_eval_log(pufferl.vec, env_out);
    for (int i = 0; i < env_out->size; i++) {
        env_dict[env_out->items[i].key] = env_out->items[i].value;
    }
    result["env"] = env_dict;

    return result;
}

void python_vec_recv(pybind11::object pufferl_obj, int buf) {
    // Not used in static/OMP path
}

void python_vec_send(pybind11::object pufferl_obj, int buf) {
    // Not used in static/OMP path
}

void render(pybind11::object pufferl_obj, int env_id) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    static_vec_render(pufferl.vec, env_id);
}

void rollouts(pybind11::object pufferl_obj) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    pybind11::gil_scoped_release no_gil;
    double t0 = wall_clock();

    // Zero state buffers (primary + every frozen bank, so all banks see fresh
    // state symmetrically — otherwise frozen banks accumulate indefinitely while
    // primary resets, giving primary an unfair in-distribution advantage).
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
    pufferl.profile.accum[PROF_ROLLOUT] += sec * 1000.0f;  // store as ms

    float eval_prof[NUM_EVAL_PROF];
    static_vec_read_profile(pufferl.vec, eval_prof);
    pufferl.profile.accum[PROF_EVAL_GPU] += eval_prof[EVAL_GPU];
    pufferl.profile.accum[PROF_EVAL_ENV] += eval_prof[EVAL_ENV_STEP];
    pufferl.global_step += pufferl.hypers.horizon * pufferl.hypers.total_agents;
}

pybind11::dict train(pybind11::object pufferl_obj) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    {
        pybind11::gil_scoped_release no_gil;
        train_impl(pufferl);
    }
    pybind11::dict losses;
    return losses;
}

void puf_close(pybind11::object pufferl_obj) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    close_impl(pufferl);
}

void py_snapshot_ref_weights(pybind11::object pufferl_obj) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    pybind11::gil_scoped_release no_gil;
    snapshot_ref_weights_impl(pufferl);
}

void py_snapshot_ref_anchor(pybind11::object pufferl_obj) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    pybind11::gil_scoped_release no_gil;
    snapshot_ref_anchor_impl(pufferl);
}

pybind11::dict py_bc_train(pybind11::object pufferl_obj, const std::string& path, int epochs,
                           float lr, float press_weight, float rare_weight, float rare_freq,
                           int max_eps, bool snapshot_anchor) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    BcStats st;
    {
        pybind11::gil_scoped_release no_gil;
        st = bc_train_impl(pufferl, path, epochs, lr, press_weight, rare_weight, rare_freq,
                           max_eps, snapshot_anchor);
    }
    pybind11::dict d;
    d["init_loss"] = st.init_loss;
    d["loss"] = st.loss;
    pybind11::list acc;
    for (int h = 0; h < st.num_atns; h++) acc.append(st.acc[h]);
    d["acc"] = acc;
    d["wall_s"] = st.wall_s;
    d["frames_per_s"] = st.frames_per_s;
    d["eps"] = st.eps;
    d["total_frames"] = st.total_frames;
    d["trained_frames"] = st.trained_frames;
    d["steps"] = st.steps;
    return d;
}

void save_weights(pybind11::object pufferl_obj, const std::string& path) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    int64_t nbytes = numel(pufferl.master_weights.shape) * sizeof(float);
    std::vector<char> buf(nbytes);
    cudaMemcpy(buf.data(), pufferl.master_weights.data, nbytes, cudaMemcpyDeviceToHost);
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) throw std::runtime_error("Failed to open " + path + " for writing");
    fwrite(buf.data(), 1, nbytes, f);
    fclose(f);
}

void load_weights(pybind11::object pufferl_obj, const std::string& path) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    int64_t nbytes = numel(pufferl.master_weights.shape) * sizeof(float);
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("Failed to open " + path + " for reading");
    // Verify file size matches
    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (file_size != nbytes) {
        fclose(f);
        throw std::runtime_error("Weight file size mismatch: expected " +
            std::to_string(nbytes) + " bytes, got " + std::to_string(file_size));
    }
    std::vector<char> buf(nbytes);
    size_t nread = fread(buf.data(), 1, nbytes, f);
    if ((int64_t)nread != nbytes) {
        fclose(f);
        throw std::runtime_error("Failed to read weight file");
    }
    fclose(f);
    cudaMemcpy(pufferl.master_weights.data, buf.data(), nbytes, cudaMemcpyHostToDevice);
    if (USE_BF16) {
        int n = numel(pufferl.param_puf.shape);
        cast<<<grid_size(n), BLOCK_SIZE, 0, pufferl.default_stream>>>(
            pufferl.param_puf.data, pufferl.master_weights.data, n);
    }
}

// Full training state (.state). save_weights/load_weights (.bin) are unchanged.
// Layout: PufStateHeader, then master_weights (wb_bytes fp32), then
// muon.mb_puf (wb_bytes fp32), then ref_param_puf (ref_bytes) iff has_ref.
struct PufStateHeader {
    char magic[4];             // "PST1"
    uint32_t version;          // 1
    uint64_t wb_bytes;         // numel(master_weights) * 4
    uint64_t ref_bytes;        // numel(ref_param_puf) * precision_bytes, 0 if !has_ref
    uint32_t has_ref;
    uint32_t precision_bytes;  // sizeof(precision_t) of the build that wrote it
    int64_t epoch;
    int64_t global_step;
};
static_assert(sizeof(PufStateHeader) == 48, "PufStateHeader layout changed");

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

pybind11::dict save_state(pybind11::object pufferl_obj, const std::string& path) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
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

    std::vector<char> buf(std::max(wb_bytes, ref_bytes));
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) throw std::runtime_error("Failed to open " + tmp + " for writing");
    state_fwrite(f, &h, sizeof(h), tmp);
    cudaMemcpy(buf.data(), pufferl.master_weights.data, wb_bytes, cudaMemcpyDeviceToHost);
    state_fwrite(f, buf.data(), wb_bytes, tmp);
    cudaMemcpy(buf.data(), pufferl.muon.mb_puf.data, wb_bytes, cudaMemcpyDeviceToHost);
    state_fwrite(f, buf.data(), wb_bytes, tmp);
    if (has_ref) {
        cudaMemcpy(buf.data(), pufferl.ref_param_puf.data, ref_bytes, cudaMemcpyDeviceToHost);
        state_fwrite(f, buf.data(), ref_bytes, tmp);
    }
    if (fclose(f) != 0) throw std::runtime_error("save_state: fclose failed for " + tmp);
    if (rename(tmp.c_str(), path.c_str()) != 0) {
        throw std::runtime_error("save_state: rename " + tmp + " -> " + path + " failed");
    }
    pybind11::dict d;
    d["epoch"] = (long)h.epoch;
    d["global_step"] = (long)h.global_step;
    d["has_ref"] = has_ref;
    d["bytes"] = (long)(sizeof(h) + 2 * wb_bytes + ref_bytes);
    return d;
}

// Restores master_weights (+ bf16 param sync), Muon momentum, and the ref_kl
// anchor when present in the file and enabled in this PuffeRL. Does NOT touch
// pufferl.epoch / global_step: they are returned so Python decides the schedule.
pybind11::dict load_state(pybind11::object pufferl_obj, const std::string& path) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    uint64_t wb_bytes = (uint64_t)numel(pufferl.master_weights.shape) * sizeof(float);
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("Failed to open " + path + " for reading");
    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    PufStateHeader h = {};
    if (file_size < (long)sizeof(h)) {
        fclose(f);
        throw std::runtime_error("load_state: " + path + " is smaller than the header");
    }
    state_fread(f, &h, sizeof(h), path);
    if (memcmp(h.magic, "PST1", 4) != 0) {
        fclose(f);
        throw std::runtime_error("load_state: bad magic in " + path + " (not a PST1 state file)");
    }
    if (h.version != 1) {
        fclose(f);
        throw std::runtime_error("load_state: unsupported version " + std::to_string(h.version));
    }
    if (h.wb_bytes != wb_bytes) {
        fclose(f);
        throw std::runtime_error("load_state: wb_bytes mismatch: file " + std::to_string(h.wb_bytes) +
            " vs model " + std::to_string(wb_bytes));
    }
    uint64_t expect = sizeof(h) + 2 * h.wb_bytes + (h.has_ref ? h.ref_bytes : 0);
    if ((uint64_t)file_size != expect) {
        fclose(f);
        throw std::runtime_error("load_state: file size " + std::to_string(file_size) +
            " != expected " + std::to_string(expect));
    }
    bool can_ref = pufferl.ref_kl_enabled && pufferl.ref_param_puf.data != nullptr;
    uint64_t my_ref_bytes = can_ref ? (uint64_t)numel(pufferl.ref_param_puf.shape) * sizeof(precision_t) : 0;
    if (h.has_ref && can_ref && (h.ref_bytes != my_ref_bytes || h.precision_bytes != sizeof(precision_t))) {
        fclose(f);
        throw std::runtime_error("load_state: ref_weights mismatch: file " + std::to_string(h.ref_bytes) +
            " bytes @" + std::to_string(h.precision_bytes) + "B vs model " + std::to_string(my_ref_bytes) +
            " bytes @" + std::to_string(sizeof(precision_t)) + "B");
    }

    std::vector<char> master(wb_bytes), mom(wb_bytes), ref;
    state_fread(f, master.data(), wb_bytes, path);
    state_fread(f, mom.data(), wb_bytes, path);
    bool ref_restored = false;
    if (h.has_ref && can_ref) {
        ref.resize(h.ref_bytes);
        state_fread(f, ref.data(), h.ref_bytes, path);
        ref_restored = true;
    }
    fclose(f);

    cudaDeviceSynchronize();
    cudaMemcpy(pufferl.master_weights.data, master.data(), wb_bytes, cudaMemcpyHostToDevice);
    if (USE_BF16) {
        int n = numel(pufferl.param_puf.shape);
        cast<<<grid_size(n), BLOCK_SIZE, 0, pufferl.default_stream>>>(
            pufferl.param_puf.data, pufferl.master_weights.data, n);
    }
    cudaMemcpy(pufferl.muon.mb_puf.data, mom.data(), wb_bytes, cudaMemcpyHostToDevice);
    if (ref_restored) {
        cudaMemcpy(pufferl.ref_param_puf.data, ref.data(), h.ref_bytes, cudaMemcpyHostToDevice);
    }
    cudaDeviceSynchronize();

    fprintf(stderr, "[pufferlib] load_state %s: master_weights + muon momentum (%llu B each) restored; "
            "ref anchor %s; saved epoch=%lld global_step=%lld (not applied)\n",
            path.c_str(), (unsigned long long)wb_bytes,
            ref_restored ? "restored" : (h.has_ref ? "in file but ref_kl disabled here, skipped"
                                                   : "absent in file, left as-is"),
            (long long)h.epoch, (long long)h.global_step);

    pybind11::dict d;
    d["epoch"] = (long)h.epoch;
    d["global_step"] = (long)h.global_step;
    d["has_ref"] = (bool)h.has_ref;
    d["ref_restored"] = ref_restored;
    d["bytes"] = (long)file_size;
    return d;
}

int py_add_frozen_bank(py::object pufferl_obj, int slice_size,
                       int hidden_size, int num_layers) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    return pufferl_add_frozen_bank(&pufferl, slice_size, hidden_size, num_layers);
}

void py_load_frozen_bank(py::object pufferl_obj, int bank_idx, const std::string& path) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    pufferl_load_frozen_bank(&pufferl, bank_idx, path.c_str());
}

void py_set_agent_perm(py::object pufferl_obj, py::array_t<int> perm) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    auto buf = perm.request();
    if (buf.ndim != 1) throw std::runtime_error("agent_perm must be 1-D");
    if ((int)buf.shape[0] != pufferl.vec->total_agents) {
        throw std::runtime_error("agent_perm length must equal total_agents");
    }
    pufferl_set_agent_perm(&pufferl, (const int*)buf.ptr);
}

void py_set_env_tags(py::object pufferl_obj, py::array_t<int> tags) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    auto buf = tags.request();
    if (buf.ndim != 1) throw std::runtime_error("env_tags must be 1-D");
    int num_envs = pufferl_num_envs(&pufferl);
    if ((int)buf.shape[0] != num_envs) {
        throw std::runtime_error("env_tags length must equal num_envs");
    }
    pufferl_set_env_tags(&pufferl, (const int*)buf.ptr);
}

int py_count_aligned(py::object pufferl_obj, int tag_value, int reset_flags) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    return pufferl_count_aligned(&pufferl, tag_value, reset_flags);
}

int py_num_envs(py::object pufferl_obj) {
    PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
    return pufferl_num_envs(&pufferl);
}

void py_puff_advantage(
        long long values_ptr, long long rewards_ptr,
        long long dones_ptr,  long long importance_ptr,
        long long advantages_ptr,
        int num_steps, int horizon,
        float gamma, float lambda, float rho_clip, float c_clip) {
    constexpr int N = 16 / sizeof(precision_t);
    int blocks = grid_size(num_steps);
    auto kernel = (horizon % N == 0) ? puff_advantage : puff_advantage_scalar;
    kernel<<<blocks, 256>>>(
        (const precision_t*)values_ptr, (const precision_t*)rewards_ptr,
        (const precision_t*)dones_ptr,  (const precision_t*)importance_ptr,
        (precision_t*)advantages_ptr,
        gamma, lambda, rho_clip, c_clip, num_steps, horizon);
}

double get_config(py::dict& kwargs, const char* key) {
    if (!kwargs.contains(key)) {
        throw std::runtime_error(std::string("Missing config key: ") + key);
    }
    try {
        return kwargs[key].cast<double>();
    } catch (const py::cast_error& e) {
        throw std::runtime_error(std::string("Failed to cast config key '") + key + "': " + e.what());
    }
}

double get_config_opt(py::dict& kwargs, const char* key, double dflt) {
    if (!kwargs.contains(key)) return dflt;
    try {
        return kwargs[key].cast<double>();
    } catch (const py::cast_error&) {
        return dflt;
    }
}

Dict* py_dict_to_c_dict(py::dict py_dict) {
    Dict* c_dict = create_dict(py_dict.size() + 1);
    for (auto item : py_dict) {
        const char* key = PyUnicode_AsUTF8(item.first.ptr());
        if (py::isinstance<py::str>(item.second)) {
            std::string s = item.second.cast<std::string>();
            dict_set_ptr(c_dict, strdup(key), strdup(s.c_str()));
            continue;
        }
        try {
            dict_set(c_dict, strdup(key), item.second.cast<double>());
        } catch (const py::cast_error&) {
            // Skip unsupported values
        }
    }
    return c_dict;
}

// ============================================================================
// Python-facing VecEnv: wraps StaticVec for use from python_pufferl.py.
// After vec_step(), GPU buffers are current — Python wraps them zero-copy
// with torch.from_blob(ptr, shape, dtype, device='cuda').
// ============================================================================

struct VecEnv {
    StaticVec* vec;
    int total_agents;
    int obs_size;
    int num_atns;
    std::vector<int> act_sizes;
    std::string obs_dtype;
    size_t obs_elem_size;
    int gpu;
};

std::unique_ptr<VecEnv> create_vec(py::dict args, int gpu) {
    py::dict vec_kwargs = args["vec"].cast<py::dict>();
    py::dict env_kwargs = args["env"].cast<py::dict>();

    int total_agents = (int)get_config(vec_kwargs, "total_agents");
    int num_buffers  = (int)get_config(vec_kwargs, "num_buffers");

    Dict* vec_dict = py_dict_to_c_dict(vec_kwargs);
    Dict* env_dict = py_dict_to_c_dict(env_kwargs);

    auto ve = std::make_unique<VecEnv>();
    ve->gpu = gpu;
    {
        py::gil_scoped_release no_gil;
        ve->vec = create_static_vec(total_agents, num_buffers, gpu, vec_dict, env_dict);
    }
    ve->total_agents  = total_agents;
    ve->obs_size      = get_obs_size();
    ve->num_atns      = get_num_atns();
    {
        int* raw = get_act_sizes();
        int  n   = get_num_act_sizes();
        ve->act_sizes = std::vector<int>(raw, raw + n);
    }
    ve->obs_dtype     = std::string(get_obs_dtype());
    ve->obs_elem_size = get_obs_elem_size();
    return ve;
}

void vec_reset(VecEnv& ve) {
    py::gil_scoped_release no_gil;
    static_vec_reset(ve.vec);
}

void gpu_vec_step_py(VecEnv& ve, long long actions_ptr) {
    cudaMemcpy(ve.vec->gpu_actions, (void*)actions_ptr,
        (size_t)ve.total_agents * ve.num_atns * sizeof(float),
        cudaMemcpyDeviceToDevice);
    {
        py::gil_scoped_release no_gil;
        gpu_vec_step(ve.vec);
    }
}

void cpu_vec_step_py(VecEnv& ve, long long actions_ptr) {
    memcpy(ve.vec->actions, (void*)actions_ptr,
        (size_t)ve.total_agents * ve.num_atns * sizeof(float));
    {
        py::gil_scoped_release no_gil;
        cpu_vec_step(ve.vec);
    }
}

py::dict vec_log(VecEnv& ve) {
    Dict* out = create_dict(32);
    static_vec_log(ve.vec, out);
    py::dict result;
    for (int i = 0; i < out->size; i++) {
        result[out->items[i].key] = out->items[i].value;
    }
    free(out->items);
    free(out);
    return result;
}

void vec_close(VecEnv& ve) {
    static_vec_close(ve.vec);
    ve.vec = nullptr;
}

std::unique_ptr<PuffeRL> create_pufferl(py::dict args) {
    py::dict train_kwargs = args["train"].cast<py::dict>();
    py::dict vec_kwargs = args["vec"].cast<py::dict>();
    py::dict env_kwargs = args["env"].cast<py::dict>();
    py::dict policy_kwargs = args["policy"].cast<py::dict>();

    HypersT hypers;
    // Layout (total_agents and num_buffers come from vec config)
    hypers.total_agents = get_config(vec_kwargs, "total_agents");
    hypers.num_buffers = get_config(vec_kwargs, "num_buffers");
    hypers.num_threads = get_config(vec_kwargs, "num_threads");
    hypers.horizon = get_config(train_kwargs, "horizon");
    // Model architecture (num_atns computed from env in C++)
    hypers.hidden_size = get_config(policy_kwargs, "hidden_size");
    hypers.num_layers = get_config(policy_kwargs, "num_layers");
    // Learning rate
    hypers.lr = get_config(train_kwargs, "learning_rate");
    hypers.min_lr_ratio = get_config(train_kwargs, "min_lr_ratio");
    hypers.anneal_lr = get_config(train_kwargs, "anneal_lr");
    // Optimizer
    hypers.momentum = get_config(train_kwargs, "momentum");
    // Training
    hypers.minibatch_size = get_config(train_kwargs, "minibatch_size");
    hypers.replay_ratio = get_config(train_kwargs, "replay_ratio");
    hypers.total_timesteps = get_config(train_kwargs, "total_timesteps");
    hypers.max_grad_norm = get_config(train_kwargs, "max_grad_norm");
    // PPO
    hypers.clip_coef = get_config(train_kwargs, "clip_coef");
    hypers.vf_clip_coef = get_config(train_kwargs, "vf_clip_coef");
    hypers.vf_coef = get_config(train_kwargs, "vf_coef");
    hypers.ent_coef = get_config(train_kwargs, "ent_coef");
    hypers.min_ent_coef_ratio = get_config(train_kwargs, "min_ent_coef_ratio");
    hypers.anneal_ent_coef = get_config(train_kwargs, "anneal_ent_coef");
    hypers.ent_target = (float)get_config_opt(train_kwargs, "ent_target", 0.0);
    hypers.ent_min = (float)get_config_opt(train_kwargs, "ent_min", 1e-4);
    hypers.ent_max = (float)get_config_opt(train_kwargs, "ent_max", 0.1);
    hypers.ent_alpha = (float)get_config_opt(train_kwargs, "ent_alpha", 0.2);
    hypers.ent_gain = (float)get_config_opt(train_kwargs, "ent_gain", 0.5);
    // GAE
    hypers.gamma = get_config(train_kwargs, "gamma");
    hypers.gae_lambda = get_config(train_kwargs, "gae_lambda");
    // VTrace
    hypers.vtrace_rho_clip = get_config(train_kwargs, "vtrace_rho_clip");
    hypers.vtrace_c_clip = get_config(train_kwargs, "vtrace_c_clip");
    // Priority
    hypers.prio_alpha = get_config(train_kwargs, "prio_alpha");
    hypers.prio_beta0 = get_config(train_kwargs, "prio_beta0");
    hypers.anneal_prio_beta = get_config(train_kwargs, "anneal_prio_beta");
    // Curriculum state buffer
    hypers.state_buffer_size = get_config(train_kwargs, "state_buffer_size");
    hypers.cl_frac = get_config(train_kwargs, "cl_frac");
    hypers.anneal_cl = get_config(train_kwargs, "anneal_cl");
    hypers.warmup_states = get_config(train_kwargs, "warmup_states");
    hypers.state_checkpoint_interval = get_config(train_kwargs, "state_checkpoint_interval");
    hypers.explore_alpha = get_config(train_kwargs, "explore_alpha");
    hypers.explore_beta = get_config(train_kwargs, "explore_beta");
    hypers.explore_decay = get_config(train_kwargs, "explore_decay");
    hypers.reset_state = get_config(args, "reset_state");
    hypers.carry_state = (bool)get_config_opt(train_kwargs, "carry_state", 0.0);
    hypers.critic_obs_size = (int)get_config_opt(train_kwargs, "critic_obs_size", 0.0);
    if (hypers.critic_obs_size == 0) {
        hypers.critic_obs_size = (int)get_config_opt(env_kwargs, "critic_obs_size", 0.0);
    }
    hypers.detach_critic = (int)get_config_opt(train_kwargs, "detach_critic", 0.0);
    hypers.reward_clip = (float)get_config_opt(train_kwargs, "reward_clip", 1.0);
    hypers.ref_kl_coef = (float)get_config_opt(train_kwargs, "ref_kl_coef", 0.0);
    hypers.ref_kl_end = (float)get_config_opt(train_kwargs, "ref_kl_end", 0.0);
    hypers.ref_kl_anneal_steps = (long)get_config_opt(train_kwargs, "ref_kl_anneal_steps", 0.0);
    hypers.critic_warmup_epochs = (int)get_config_opt(train_kwargs, "critic_warmup_epochs", 0.0);
    // Base-level config ([base] section becomes top-level in args)
    hypers.cudagraphs = get_config(args, "cudagraphs");
    hypers.profile = get_config(args, "profile");
    // Multi-GPU / device selection
    hypers.rank = get_config(args, "rank");
    hypers.world_size = get_config(args, "world_size");
    hypers.gpu_id = get_config(args, "gpu_id");
    hypers.nccl_id = args["nccl_id"].cast<std::string>();
    // Seed
    hypers.seed = get_config(args, "seed");

    int device_count = 0;
    cudaGetDeviceCount(&device_count);
    assert(device_count > 0 && "CUDA is not available");

    std::string env_name = args["env_name"].cast<std::string>();
    Dict* vec_dict = py_dict_to_c_dict(vec_kwargs.cast<py::dict>());
    py::dict env_py = env_kwargs.cast<py::dict>();
    if (hypers.critic_obs_size > 0 && !env_py.contains("critic_obs_size")) {
        env_py["critic_obs_size"] = hypers.critic_obs_size;
    }
    Dict* env_dict = py_dict_to_c_dict(env_py);

    std::unique_ptr<PuffeRL> pufferl;
    {
        pybind11::gil_scoped_release no_gil;
        pufferl = create_pufferl_impl(hypers, env_name, vec_dict, env_dict);
    }

    if (!pufferl) {
        throw std::runtime_error("OOM: failed to allocate training or curriculum state buffers");
    }

    return pufferl;
}

PYBIND11_MODULE(_C, m) {
    // Multi-GPU: generate NCCL unique ID (call on rank 0, pass bytes to all ranks)
    m.def("get_nccl_id", []() {
        ncclUniqueId id;
        ncclGetUniqueId(&id);
        return py::bytes(reinterpret_cast<char*>(&id), sizeof(id));
    });
    // Standalone utilization monitor (no PuffeRL instance needed)
    m.def("get_utilization", [](int gpu_id) {
        static bool nvml_inited = false;
        if (!nvml_inited) { nvmlInit(); nvml_inited = true; }

        py::dict util_dict;
        nvmlDevice_t device;
        nvmlDeviceGetHandleByIndex(gpu_id, &device);

        nvmlUtilization_t util;
        nvmlDeviceGetUtilizationRates(device, &util);
        util_dict["gpu_percent"] = (float)util.gpu;

        nvmlMemory_t mem;
        nvmlDeviceGetMemoryInfo(device, &mem);
        util_dict["gpu_mem"] = 100.0f * (float)mem.used / (float)mem.total;

        size_t cuda_free, cuda_total;
        cudaMemGetInfo(&cuda_free, &cuda_total);
        util_dict["vram_used_gb"] = (float)(cuda_total - cuda_free) / (1024.0f * 1024.0f * 1024.0f);
        util_dict["vram_total_gb"] = (float)cuda_total / (1024.0f * 1024.0f * 1024.0f);

        long rss_kb = 0;
        FILE* f = fopen("/proc/self/status", "r");
        if (f) {
            char line[256];
            while (fgets(line, sizeof(line), f)) {
                if (sscanf(line, "VmRSS: %ld", &rss_kb) == 1) break;
            }
            fclose(f);
        }
        util_dict["cpu_mem_gb"] = (float)rss_kb / (1024.0f * 1024.0f);

        return util_dict;
    });

    m.attr("precision_bytes") = (int)sizeof(precision_t);
    m.attr("env_name") = PUFFER_STRINGIFY(ENV_NAME);
    m.attr("gpu") = 1;

    // Core functions
    m.def("log", &puf_log);
    m.def("eval_log", &puf_eval_log);
    m.def("render", &render);
    m.def("rollouts", &rollouts);
    m.def("train", &train);
    m.def("close", &puf_close);
    m.def("snapshot_ref_weights", &py_snapshot_ref_weights);
    m.def("snapshot_ref_anchor", &py_snapshot_ref_anchor);
#ifdef MY_SET_PARAM
    // Runtime env knob (e.g. luminite goexplore_p annealing). Returns pools updated, -1 = unknown key.
    m.def("set_env_param", [](const std::string& key, double value) {
        return (int)MY_SET_PARAM(key.c_str(), value);
    }, py::arg("key"), py::arg("value"));
#endif
    m.def("bc_train", &py_bc_train,
          py::arg("pufferl"), py::arg("path"), py::arg("epochs") = 1, py::arg("lr") = 0.003f,
          py::arg("press_weight") = 4.0f, py::arg("rare_weight") = 6.0f,
          py::arg("rare_freq") = 0.05f, py::arg("max_eps") = 0,
          py::arg("snapshot_anchor") = true);
    m.def("save_weights", &save_weights);
    m.def("load_weights", &load_weights);
    m.def("save_state", &save_state, py::arg("pufferl"), py::arg("path"));
    m.def("load_state", &load_state, py::arg("pufferl"), py::arg("path"));
    m.def("add_frozen_bank", &py_add_frozen_bank);
    m.def("load_frozen_bank", &py_load_frozen_bank);
    m.def("set_agent_perm", &py_set_agent_perm);
    m.def("set_env_tags", &py_set_env_tags);
    m.def("count_aligned", &py_count_aligned);
    m.def("num_envs", &py_num_envs);
    m.def("python_vec_recv", &python_vec_recv);
    m.def("python_vec_send", &python_vec_send);
    m.def("debug_forward_obs", [](PuffeRL& pufferl, py::array_t<float, py::array::c_style | py::array::forcecast> obs_np) {
        auto buf = obs_np.request();
        if (buf.ndim != 2) throw std::runtime_error("obs_np must be 2D");
        int B = (int)buf.shape[0];
        int D = (int)buf.shape[1];
        int batch = pufferl.hypers.total_agents / pufferl.hypers.num_buffers;
        if (B != batch || D != pufferl.policy.input_dim) {
            throw std::runtime_error("obs_np shape must match (agents_per_buffer, input_dim)");
        }
        const float* h_obs = (const float*)buf.ptr;
        std::vector<precision_t> h_puf((size_t)B * D);
        for (int i = 0; i < B * D; i++) h_puf[i] = from_float(h_obs[i]);
        precision_t* d_obs = nullptr;
        cudaMalloc(&d_obs, (size_t)B * D * sizeof(precision_t));
        cudaMemcpy(d_obs, h_puf.data(), (size_t)B * D * sizeof(precision_t), cudaMemcpyHostToDevice);
        PrecisionTensor obs_t = {.data = d_obs, .shape = {B, D}};
        PrecisionTensor state_t = pufferl.buffer_states[0];
        cudaMemset(state_t.data, 0, (size_t)numel(state_t.shape) * sizeof(precision_t));
        policy_set_terminals(pufferl.buffer_activations[0], nullptr);
        PrecisionTensor dec_out = policy_forward(&pufferl.policy, pufferl.weights,
            pufferl.buffer_activations[0], obs_t, state_t, pufferl.default_stream);
        cudaStreamSynchronize(pufferl.default_stream);
        int od1 = dec_out.shape[1];
        int od = od1 - 1;
        std::vector<precision_t> h_dec((size_t)B * od1);
        cudaMemcpy(h_dec.data(), dec_out.data, (size_t)B * od1 * sizeof(precision_t), cudaMemcpyDeviceToHost);
        cudaFree(d_obs);
        py::array_t<float> logits_out({B, od});
        py::array_t<float> values_out({B});
        auto l_ptr = logits_out.mutable_unchecked<2>();
        auto v_ptr = values_out.mutable_unchecked<1>();
        for (int b = 0; b < B; b++) {
            for (int j = 0; j < od; j++) l_ptr(b, j) = to_float(h_dec[(size_t)b * od1 + j]);
            v_ptr(b) = to_float(h_dec[(size_t)b * od1 + od]);
        }
        return py::make_tuple(logits_out, values_out);
    });
    m.def("debug_critic_grad_norm", [](PuffeRL& pufferl) {
        int off = pufferl.policy.critic_param_offset;
        int cnt = pufferl.policy.critic_param_count;
        if (cnt <= 0) return 0.0;
        cudaDeviceSynchronize();
        std::vector<precision_t> h_grad((size_t)cnt);
        cudaMemcpy(h_grad.data(), pufferl.grad_puf.data + off,
                   (size_t)cnt * sizeof(precision_t), cudaMemcpyDeviceToHost);
        double sq = 0.0;
        for (int i = 0; i < cnt; i++) {
            double g = (double)to_float(h_grad[i]);
            if (!std::isfinite(g)) return std::numeric_limits<double>::quiet_NaN();
            sq += g * g;
        }
        return std::sqrt(sq);
    });
    py::class_<Policy>(m, "Policy");
    py::class_<Muon>(m, "Muon");
    py::class_<Allocator>(m, "Allocator")
        .def(py::init<>());

    py::class_<HypersT>(m, "HypersT")
        .def_readwrite("horizon", &HypersT::horizon)
        .def_readwrite("total_agents", &HypersT::total_agents)
        .def_readwrite("num_buffers", &HypersT::num_buffers)
        .def_readwrite("num_atns", &HypersT::num_atns)
        .def_readwrite("hidden_size", &HypersT::hidden_size)

        .def_readwrite("replay_ratio", &HypersT::replay_ratio)
        .def_readwrite("num_layers", &HypersT::num_layers)
        .def_readwrite("lr", &HypersT::lr)
        .def_readwrite("min_lr_ratio", &HypersT::min_lr_ratio)
        .def_readwrite("anneal_lr", &HypersT::anneal_lr)
        .def_readwrite("momentum", &HypersT::momentum)
        .def_readwrite("total_timesteps", &HypersT::total_timesteps)
        .def_readwrite("max_grad_norm", &HypersT::max_grad_norm)
        .def_readwrite("clip_coef", &HypersT::clip_coef)
        .def_readwrite("vf_clip_coef", &HypersT::vf_clip_coef)
        .def_readwrite("vf_coef", &HypersT::vf_coef)
        .def_readwrite("ent_coef", &HypersT::ent_coef)
        .def_readwrite("min_ent_coef_ratio", &HypersT::min_ent_coef_ratio)
        .def_readwrite("anneal_ent_coef", &HypersT::anneal_ent_coef)
        .def_readwrite("ent_target", &HypersT::ent_target)
        .def_readwrite("ent_min", &HypersT::ent_min)
        .def_readwrite("ent_max", &HypersT::ent_max)
        .def_readwrite("ent_alpha", &HypersT::ent_alpha)
        .def_readwrite("ent_gain", &HypersT::ent_gain)
        .def_readwrite("gamma", &HypersT::gamma)
        .def_readwrite("gae_lambda", &HypersT::gae_lambda)
        .def_readwrite("vtrace_rho_clip", &HypersT::vtrace_rho_clip)
        .def_readwrite("vtrace_c_clip", &HypersT::vtrace_c_clip)
        .def_readwrite("prio_alpha", &HypersT::prio_alpha)
        .def_readwrite("prio_beta0", &HypersT::prio_beta0)
        .def_readwrite("anneal_prio_beta", &HypersT::anneal_prio_beta)
        .def_readwrite("state_buffer_size", &HypersT::state_buffer_size)
        .def_readwrite("cl_frac", &HypersT::cl_frac)
        .def_readwrite("anneal_cl", &HypersT::anneal_cl)
        .def_readwrite("warmup_states", &HypersT::warmup_states)
        .def_readwrite("state_checkpoint_interval", &HypersT::state_checkpoint_interval)
        .def_readwrite("explore_alpha", &HypersT::explore_alpha)
        .def_readwrite("explore_beta", &HypersT::explore_beta)
        .def_readwrite("explore_decay", &HypersT::explore_decay)
        .def_readwrite("cudagraphs", &HypersT::cudagraphs)
        .def_readwrite("carry_state", &HypersT::carry_state)
        .def_readwrite("critic_obs_size", &HypersT::critic_obs_size)
        .def_readwrite("detach_critic", &HypersT::detach_critic)
        .def_readwrite("reward_clip", &HypersT::reward_clip)
        .def_readwrite("ref_kl_coef", &HypersT::ref_kl_coef)
        .def_readwrite("ref_kl_end", &HypersT::ref_kl_end)
        .def_readwrite("ref_kl_anneal_steps", &HypersT::ref_kl_anneal_steps)
        .def_readwrite("critic_warmup_epochs", &HypersT::critic_warmup_epochs)
        .def_readwrite("profile", &HypersT::profile)
        .def_readwrite("rank", &HypersT::rank)
        .def_readwrite("world_size", &HypersT::world_size)
        .def_readwrite("gpu_id", &HypersT::gpu_id)
        .def_readwrite("nccl_id", &HypersT::nccl_id);

    py::class_<PrecisionTensor>(m, "PrecisionTensor")
        .def("__repr__", [](const PrecisionTensor& t) { return std::string(puf_repr(&t)); })
        .def("ndim", [](const PrecisionTensor& t) { return ndim(t.shape); })
        .def("numel", [](const PrecisionTensor& t) { return numel(t.shape); });
    py::class_<FloatTensor>(m, "FloatTensor")
        .def("__repr__", [](const FloatTensor& t) { return std::string(puf_repr(&t)); })
        .def("ndim", [](const FloatTensor& t) { return ndim(t.shape); })
        .def("numel", [](const FloatTensor& t) { return numel(t.shape); });

    py::class_<RolloutBuf>(m, "RolloutBuf")
        .def_readwrite("observations", &RolloutBuf::observations)
        .def_readwrite("actions", &RolloutBuf::actions)
        .def_readwrite("values", &RolloutBuf::values)
        .def_readwrite("logprobs", &RolloutBuf::logprobs)
        .def_readwrite("rewards", &RolloutBuf::rewards)
        .def_readwrite("terminals", &RolloutBuf::terminals)
        .def_readwrite("ratio", &RolloutBuf::ratio)
        .def_readwrite("importance", &RolloutBuf::importance);

    m.def("uptime", [](py::object pufferl_obj) -> double {
        PuffeRL& pufferl = pufferl_obj.cast<PuffeRL&>();
        double now = wall_clock();
        return now - pufferl.start_time;
    });
    m.def("puff_advantage", &py_puff_advantage);
    m.def("create_vec", &create_vec, py::arg("args"), py::arg("gpu") = 1);
    py::class_<VecEnv, std::unique_ptr<VecEnv>>(m, "VecEnv")
        .def_readonly("total_agents",  &VecEnv::total_agents)
        .def_readonly("obs_size",      &VecEnv::obs_size)
        .def_readonly("num_atns",      &VecEnv::num_atns)
        .def_readonly("act_sizes",     &VecEnv::act_sizes)
        .def_readonly("obs_dtype",     &VecEnv::obs_dtype)
        .def_readonly("obs_elem_size", &VecEnv::obs_elem_size)
        .def_readonly("gpu",           &VecEnv::gpu)
        // GPU buffer pointers — wrap with torch.from_blob(..., device='cuda')
        .def_property_readonly("gpu_obs_ptr",       [](VecEnv& ve) { return (long long)ve.vec->gpu_observations.data; })
        .def_property_readonly("gpu_rewards_ptr",   [](VecEnv& ve) { return (long long)ve.vec->gpu_rewards; })
        .def_property_readonly("gpu_terminals_ptr", [](VecEnv& ve) { return (long long)ve.vec->gpu_terminals; })
        // CPU buffer pointers (same as gpu_ in CPU mode since they alias)
        .def_property_readonly("obs_ptr",       [](VecEnv& ve) { return (long long)ve.vec->observations.data; })
        .def_property_readonly("rewards_ptr",   [](VecEnv& ve) { return (long long)ve.vec->rewards; })
        .def_property_readonly("terminals_ptr", [](VecEnv& ve) { return (long long)ve.vec->terminals; })
        .def("reset", &vec_reset)
        .def("gpu_step", &gpu_vec_step_py)
        .def("cpu_step", &cpu_vec_step_py)
        .def("render", [](VecEnv& ve, int env_id) { static_vec_render(ve.vec, env_id); })
        .def("log",   &vec_log)
        .def("close", &vec_close);

    m.def("create_pufferl", &create_pufferl);
    py::class_<PuffeRL, std::unique_ptr<PuffeRL>>(m, "PuffeRL")
        .def_readwrite("policy", &PuffeRL::policy)
        .def_readwrite("muon", &PuffeRL::muon)
        .def_readwrite("hypers", &PuffeRL::hypers)
        .def_readwrite("rollouts", &PuffeRL::rollouts)
        .def_readonly("epoch", &PuffeRL::epoch)
        .def_readonly("global_step", &PuffeRL::global_step)
        .def_readonly("last_log_time", &PuffeRL::last_log_time)
        .def("num_params", [](PuffeRL& self) -> int64_t {
            return numel(self.master_weights.shape);
        });
}
