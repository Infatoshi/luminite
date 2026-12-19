// src/bc.cu - Native C/CUDA offline trajectory behavioral cloning (.lbc files).
//
// Reads a compact LBC1 trajectory file (header, int64 episode offsets, float32
// obs [frames, obs_dim], uint8 actions [frames, num_atns]) written by
// `./luminite --record`, uploads it to the GPU once, and trains the exact
// PufferLib policy (custom encoder + MinGRU + decoder) with full t=0 carried-h_0
// BPTT: each batch row walks one whole episode from its first frame in
// T=horizon chunks, carrying the MinGRU state h_T of chunk k into h_0 of chunk
// k+1. Multi-head weighted cross-entropy uses press_weight on per-head action
// changes and rare_weight on action values rarer than rare_freq in the dataset.
// Zero Python in the BC loop.

#ifndef PUFFERLIB_BC_CU
#define PUFFERLIB_BC_CU

#include <vector>
#include <string>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define BC_MAX_HEADS 8

struct LbcHeader {
    char magic[4];       // "LBC1"
    uint32_t version;    // 1
    uint32_t num_eps;
    uint32_t obs_dim;
    uint32_t num_atns;
    uint32_t act_sizes[8];
    uint32_t reserved;
    uint64_t total_frames;
};
static_assert(sizeof(LbcHeader) == 64, "LbcHeader must be 64 bytes");

struct BcStats {
    double init_loss;
    double loss;
    double acc[BC_MAX_HEADS];
    double wall_s;
    double frames_per_s;
    int eps;
    long total_frames;
    long trained_frames;
    int steps;
    int num_atns;
};

// Gather one T-chunk for B episodes. row_start[b] = global frame index of t_pos in
// episode b, row_len[b] = frames left in that episode from t_pos (<= 0: padded row).
__global__ void bc_gather_chunk_kernel(
        precision_t* __restrict__ mb_obs, uint8_t* __restrict__ mb_act,
        float* __restrict__ mb_w,
        const precision_t* __restrict__ all_obs, const uint8_t* __restrict__ all_act,
        const float* __restrict__ all_w,
        const int64_t* __restrict__ row_start, const int* __restrict__ row_len,
        int B, int T, int obs_dim, int num_atns) {
    int64_t idx = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    int64_t total = (int64_t)B * T * obs_dim;
    if (idx >= total) return;
    int d = (int)(idx % obs_dim);
    int64_t bt = idx / obs_dim;
    int t = (int)(bt % T);
    int b = (int)(bt / T);
    bool live = t < row_len[b];
    int64_t src = row_start[b] + t;
    mb_obs[idx] = live ? all_obs[src * obs_dim + d] : from_float(0.0f);
    if (d < num_atns) {
        mb_act[bt * num_atns + d] = live ? all_act[src * num_atns + d] : 0;
        mb_w[bt * num_atns + d] = live ? all_w[src * num_atns + d] : 0.0f;
    }
}

// stats: [0]=sum w*nll, [1]=sum w, [2..2+H)=correct per head, [2+H]=live tokens
// Register-cached logits (1 global read, 1 __expf pass) + device-side inv_sum_w for CUDA graph capture.
__global__ void bc_multihead_ce_kernel(
        float* __restrict__ grad_logits, float* __restrict__ grad_values,
        float* __restrict__ stats, const precision_t* __restrict__ dec_out,
        const uint8_t* __restrict__ targets, const float* __restrict__ weights,
        const int* __restrict__ act_sizes, const float* __restrict__ inv_sum_w_ptr,
        int total, int A_total, int num_atns) {
    int nt = blockIdx.x * blockDim.x + threadIdx.x;
    if (nt >= total) return;
    float inv_sum_w = *inv_sum_w_ptr;
    int fused = A_total + 1;
    const precision_t* lg = dec_out + (int64_t)nt * fused;
    float* gl = grad_logits + (int64_t)nt * A_total;
    grad_values[nt] = 0.0f;
    float loss = 0.0f, wsum = 0.0f;
    bool live = false;
    int off = 0;
    for (int h = 0; h < num_atns; h++) {
        int A = act_sizes[h];
        float w = weights[nt * num_atns + h];
        int y = targets[nt * num_atns + h];
        if (w <= 0.0f) {
            for (int j = 0; j < A; j++) gl[off + j] = 0.0f;
            off += A;
            continue;
        }
        live = true;
        if (A <= 32) {
            float ls[32];
            float ex[32];
            float mx = -INFINITY;
            int best = 0;
            for (int j = 0; j < A; j++) {
                float l = to_float(lg[off + j]);
                ls[j] = l;
                if (l > mx) { mx = l; best = j; }
            }
            float se = 0.0f;
            for (int j = 0; j < A; j++) {
                float e = __expf(ls[j] - mx);
                ex[j] = e;
                se += e;
            }
            float inv_se = 1.0f / se;
            float lse = mx + __logf(se);
            loss += w * (lse - ls[y]);
            wsum += w;
            float sc = w * inv_sum_w;
            for (int j = 0; j < A; j++) {
                float p = ex[j] * inv_se;
                gl[off + j] = sc * (p - (j == y ? 1.0f : 0.0f));
            }
            if (best == y) atomicAdd(&stats[2 + h], 1.0f);
        } else {
            float mx = -INFINITY;
            int best = 0;
            for (int j = 0; j < A; j++) {
                float l = to_float(lg[off + j]);
                if (l > mx) { mx = l; best = j; }
            }
            float se = 0.0f;
            for (int j = 0; j < A; j++) se += __expf(to_float(lg[off + j]) - mx);
            float lse = mx + __logf(se);
            loss += w * (lse - to_float(lg[off + y]));
            wsum += w;
            float sc = w * inv_sum_w;
            for (int j = 0; j < A; j++) {
                float p = __expf(to_float(lg[off + j]) - lse);
                gl[off + j] = sc * (p - (j == y ? 1.0f : 0.0f));
            }
            if (best == y) atomicAdd(&stats[2 + h], 1.0f);
        }
        off += A;
    }
    if (live) {
        atomicAdd(&stats[0], loss);
        atomicAdd(&stats[1], wsum);
        atomicAdd(&stats[2 + num_atns], 1.0f);
    }
}

static BcStats bc_train_impl(PuffeRL& pufferl, const std::string& path, int epochs, float lr,
                             float press_weight, float rare_weight, float rare_freq,
                             int max_eps, bool snapshot_anchor) {
    BcStats res = {};
    double t0 = wall_clock();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { fprintf(stderr, "[bc] cannot open %s\n", path.c_str()); return res; }
    LbcHeader hdr;
    if (fread(&hdr, sizeof(hdr), 1, f) != 1 || memcmp(hdr.magic, "LBC1", 4) != 0 || hdr.version != 1) {
        fprintf(stderr, "[bc] bad LBC1 header in %s\n", path.c_str());
        fclose(f);
        return res;
    }
    int obs_dim = (int)pufferl.env.obs.shape[1];
    int critic_obs_size = pufferl.hypers.critic_obs_size;
    int actor_obs_dim = obs_dim - critic_obs_size;
    int num_atns = (int)pufferl.env.actions.shape[1];
    if (((int)hdr.obs_dim != obs_dim && (critic_obs_size <= 0 || (int)hdr.obs_dim != actor_obs_dim))
        || (int)hdr.num_atns != num_atns || num_atns > BC_MAX_HEADS) {
        fprintf(stderr, "[bc] shape mismatch: file obs=%u atns=%u, env obs=%d (actor=%d) atns=%d\n",
                hdr.obs_dim, hdr.num_atns, obs_dim, actor_obs_dim, num_atns);
        fclose(f);
        return res;
    }
    int* env_act_sizes = get_act_sizes();
    for (int h = 0; h < num_atns; h++) {
        if ((int)hdr.act_sizes[h] != env_act_sizes[h]) {
            fprintf(stderr, "[bc] act_sizes[%d] mismatch %u vs %d\n", h, hdr.act_sizes[h], env_act_sizes[h]);
            fclose(f);
            return res;
        }
    }
    size_t n_eps = hdr.num_eps;
    size_t frames = (size_t)hdr.total_frames;
    size_t file_obs_dim = (size_t)hdr.obs_dim;
    std::vector<int64_t> offs(n_eps + 1);
    std::vector<float> h_obs(frames * (size_t)obs_dim, 0.0f);
    std::vector<uint8_t> h_act(frames * (size_t)num_atns);
    bool ok = fread(offs.data(), sizeof(int64_t), n_eps + 1, f) == n_eps + 1;
    if (ok) {
        if (file_obs_dim == (size_t)obs_dim) {
            ok = fread(h_obs.data(), sizeof(float), h_obs.size(), f) == h_obs.size();
        } else {
            std::vector<float> row(file_obs_dim);
            for (size_t i = 0; i < frames; i++) {
                if (fread(row.data(), sizeof(float), file_obs_dim, f) != file_obs_dim) {
                    ok = false;
                    break;
                }
                memcpy(&h_obs[i * (size_t)obs_dim], row.data(), file_obs_dim * sizeof(float));
            }
        }
    }
    if (ok) {
        ok = fread(h_act.data(), 1, h_act.size(), f) == h_act.size();
    }
    fclose(f);
    if (!ok || offs[n_eps] != (int64_t)frames) {
        fprintf(stderr, "[bc] truncated LBC1 file %s\n", path.c_str());
        return res;
    }
    if (max_eps > 0 && (size_t)max_eps < n_eps) n_eps = (size_t)max_eps;

    // Per-frame per-head weights: press on action change, rare on rare values.
    std::vector<double> freq[BC_MAX_HEADS];
    for (int h = 0; h < num_atns; h++) freq[h].assign(env_act_sizes[h], 0.0);
    for (size_t i = 0; i < frames; i++) {
        for (int h = 0; h < num_atns; h++) {
            int a = h_act[i * num_atns + h];
            if (a >= env_act_sizes[h]) a = env_act_sizes[h] - 1;
            h_act[i * num_atns + h] = (uint8_t)a;
            freq[h][a] += 1.0;
        }
    }
    for (int h = 0; h < num_atns; h++)
        for (auto& v : freq[h]) v /= (double)(frames > 0 ? frames : 1);
    std::vector<float> h_w(frames * (size_t)num_atns, 1.0f);
    for (size_t e = 0; e < n_eps; e++) {
        for (int64_t i = offs[e]; i < offs[e + 1]; i++) {
            for (int h = 0; h < num_atns; h++) {
                int a = h_act[i * num_atns + h];
                float w = 1.0f;
                if (i > offs[e] && a != h_act[(i - 1) * num_atns + h] && press_weight > w) w = press_weight;
                if (freq[h][a] < rare_freq && rare_weight > w) w = rare_weight;
                h_w[i * num_atns + h] = w;
            }
        }
    }

    HypersT& hypers = pufferl.hypers;
    cudaStream_t stream = pufferl.default_stream;
    int T = hypers.horizon;
    int B = (int)pufferl.train_buf.mb_obs.shape[0];
    int L = hypers.num_layers, H = hypers.hidden_size;
    int A_total = (int)pufferl.ppo_bufs_puf.grad_logits.shape[2];
    int BT = B * T;

    // One-shot upload of the whole dataset
    precision_t* d_obs = nullptr;
    float* d_tmp = nullptr;
    uint8_t *d_act = nullptr, *d_mb_act = nullptr;
    float *d_w = nullptr, *d_mb_w = nullptr, *d_stats = nullptr, *d_inv_sum_w = nullptr;
    int64_t* d_row_start = nullptr;
    int* d_row_len = nullptr;
    cudaMalloc(&d_obs, h_obs.size() * sizeof(precision_t));
    // Chunk H2D + float->precision_t cast so datasets with >2.147B obs floats
    // (>4.38M frames at obs_dim=490) never overflow int32 in cast<<<...>>> and
    // avoid allocating a second full-dataset fp32 buffer on the GPU.
    const size_t kCastChunk = (size_t)1 << 27; // 134,217,728 floats (~512 MiB)
    size_t tmp_elems = std::min(h_obs.size(), kCastChunk);
    cudaMalloc(&d_tmp, tmp_elems * sizeof(float));
    for (size_t off = 0; off < h_obs.size(); off += kCastChunk) {
        int n_chunk = (int)std::min(kCastChunk, h_obs.size() - off);
        cudaMemcpyAsync(d_tmp, h_obs.data() + off, (size_t)n_chunk * sizeof(float), cudaMemcpyHostToDevice, stream);
        cast<<<grid_size(n_chunk), BLOCK_SIZE, 0, stream>>>(d_obs + off, d_tmp, n_chunk);
    }
    cudaStreamSynchronize(stream);
    cudaFree(d_tmp);
    cudaMalloc(&d_act, h_act.size());
    cudaMalloc(&d_w, h_w.size() * sizeof(float));
    cudaMemcpy(d_act, h_act.data(), h_act.size(), cudaMemcpyHostToDevice);
    cudaMemcpy(d_w, h_w.data(), h_w.size() * sizeof(float), cudaMemcpyHostToDevice);
    cudaMalloc(&d_mb_act, (size_t)BT * num_atns);
    cudaMalloc(&d_mb_w, (size_t)BT * num_atns * sizeof(float));
    cudaMalloc(&d_stats, (BC_MAX_HEADS + 3) * sizeof(float));
    cudaMalloc(&d_inv_sum_w, sizeof(float));
    cudaMalloc(&d_row_start, (size_t)B * sizeof(int64_t));
    cudaMalloc(&d_row_len, (size_t)B * sizeof(int));

    float saved_lr = pufferl.muon.lr_val_init;
    if (pufferl.muon.lr_ptr) {
        cudaMemcpy(&saved_lr, pufferl.muon.lr_ptr, sizeof(float), cudaMemcpyDeviceToHost);
        if (lr > 0.0f) cudaMemcpy(pufferl.muon.lr_ptr, &lr, sizeof(float), cudaMemcpyHostToDevice);
    }
    // No mid-chunk resets: every row is a single episode from its first frame.
    policy_set_terminals(pufferl.train_activations, nullptr);

    uint64_t rng = (uint64_t)hypers.seed * 6364136223846793005ull + 1442695040888963407ull;
    auto next_u64 = [&rng]() -> uint64_t {
        rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
        return rng * 2685821657736338717ull;
    };
    std::vector<int> order(n_eps);
    for (size_t i = 0; i < n_eps; i++) order[i] = (int)i;
    // Pinned ring buffer for chunk descriptors so H2D copies never stall bc_stream.
    const int kPinSlots = 256;
    int64_t* p_row_start = nullptr;
    int* p_row_len = nullptr;
    float* p_inv_sw = nullptr;
    cudaMallocHost(&p_row_start, (size_t)kPinSlots * B * sizeof(int64_t));
    cudaMallocHost(&p_row_len, (size_t)kPinSlots * B * sizeof(int));
    cudaMallocHost(&p_inv_sw, (size_t)kPinSlots * sizeof(float));
    int pin_slot = 0;
    float h_stats[BC_MAX_HEADS + 3];
    bool first = true;
    long trained = 0;
    MinGRUActivations* ma = (MinGRUActivations*)pufferl.train_activations.network;
    // Use a dedicated non-blocking stream so CUDA graph capture works cleanly even if default_stream == 0.
    cudaStream_t bc_stream = nullptr;
    cudaStreamCreate(&bc_stream);
    cudaGraphExec_t bc_graph = nullptr;
    int64_t gn = (int64_t)BT * obs_dim;

    auto emit_bc_step = [&](cudaStream_t st) {
        bc_gather_chunk_kernel<<<(unsigned)((gn + BLOCK_SIZE - 1) / BLOCK_SIZE), BLOCK_SIZE, 0, st>>>(
            pufferl.train_buf.mb_obs.data, d_mb_act, d_mb_w, d_obs, d_act, d_w,
            d_row_start, d_row_len, B, T, obs_dim, num_atns);
        PrecisionTensor dec = policy_forward_train(&pufferl.policy, pufferl.weights,
            pufferl.train_activations, pufferl.train_buf.mb_obs, pufferl.train_buf.mb_state, st);
        bc_multihead_ce_kernel<<<grid_size(BT), BLOCK_SIZE, 0, st>>>(
            pufferl.ppo_bufs_puf.grad_logits.data, pufferl.ppo_bufs_puf.grad_values.data,
            d_stats, dec.data, d_mb_act, d_mb_w, pufferl.act_sizes_puf.data,
            d_inv_sum_w, BT, A_total, num_atns);
        FloatTensor empty_ls = {};
        policy_backward(&pufferl.policy, pufferl.weights, pufferl.train_activations,
            pufferl.ppo_bufs_puf.grad_logits, empty_ls, pufferl.ppo_bufs_puf.grad_values, st);
        muon_step(&pufferl.muon, pufferl.master_weights, pufferl.grad_puf, hypers.max_grad_norm, st);
        if (USE_BF16) {
            int np = numel(pufferl.param_puf.shape);
            cast<<<grid_size(np), BLOCK_SIZE, 0, st>>>(
                pufferl.param_puf.data, pufferl.master_weights.data, np);
        }
        // Carry h_T of this chunk into h_0 of the next one
        for (int l = 0; l < L; l++) {
            cudaMemcpyAsync(pufferl.train_buf.mb_state.data + (size_t)l * B * H,
                ma->scan_bufs[l].next_state.data, (size_t)B * H * sizeof(precision_t),
                cudaMemcpyDeviceToDevice, st);
        }
    };

    double t_loop0 = wall_clock();
    for (int ep = 0; ep < epochs; ep++) {
        for (int i = (int)order.size() - 1; i > 0; --i) {
            int j = (int)(next_u64() % (uint64_t)(i + 1));
            std::swap(order[i], order[j]);
        }
        cudaMemsetAsync(d_stats, 0, (BC_MAX_HEADS + 3) * sizeof(float), bc_stream);
        for (size_t b0 = 0; b0 < n_eps; b0 += (size_t)B) {
            std::vector<int> ep_idx(B);
            int max_len = 0;
            for (int b = 0; b < B; b++) {
                size_t k = b0 + (size_t)b;
                ep_idx[b] = (k < n_eps) ? order[k] : -1;
                if (ep_idx[b] >= 0) {
                    int len = (int)(offs[ep_idx[b] + 1] - offs[ep_idx[b]]);
                    if (len > max_len) max_len = len;
                }
            }
            puf_zero(&pufferl.train_buf.mb_state, bc_stream);
            for (int t_pos = 0; t_pos < max_len; t_pos += T) {
                int slot = pin_slot & (kPinSlots - 1);
                int64_t* h_rs = p_row_start + (size_t)slot * B;
                int* h_rl = p_row_len + (size_t)slot * B;
                double sum_w = 0.0;
                for (int b = 0; b < B; b++) {
                    if (ep_idx[b] < 0) { h_rs[b] = 0; h_rl[b] = 0; continue; }
                    int64_t s = offs[ep_idx[b]] + t_pos;
                    int left = (int)(offs[ep_idx[b] + 1] - s);
                    h_rs[b] = s;
                    h_rl[b] = left > 0 ? left : 0;
                    int live = std::min(left, T);
                    for (int t = 0; t < live; t++)
                        for (int h = 0; h < num_atns; h++) sum_w += h_w[(s + t) * num_atns + h];
                }
                if (sum_w <= 0.0) break;
                p_inv_sw[slot] = (float)(1.0 / sum_w);
                cudaMemcpyAsync(d_row_start, h_rs, B * sizeof(int64_t), cudaMemcpyHostToDevice, bc_stream);
                cudaMemcpyAsync(d_row_len, h_rl, B * sizeof(int), cudaMemcpyHostToDevice, bc_stream);
                cudaMemcpyAsync(d_inv_sum_w, &p_inv_sw[slot], sizeof(float), cudaMemcpyHostToDevice, bc_stream);
                pin_slot++;

                if (res.steps == 0) {
                    // Warmup eager step (also initializes cuBLAS handles before graph capture)
                    emit_bc_step(bc_stream);
                } else if (bc_graph == nullptr) {
                    cudaStreamSynchronize(bc_stream);
                    cudaGraph_t g = nullptr;
                    if (cudaStreamBeginCapture(bc_stream, cudaStreamCaptureModeThreadLocal) == cudaSuccess) {
                        emit_bc_step(bc_stream);
                        if (cudaStreamEndCapture(bc_stream, &g) == cudaSuccess && g != nullptr) {
                            if (cudaGraphInstantiate(&bc_graph, g, 0) != cudaSuccess) bc_graph = nullptr;
                            cudaGraphDestroy(g);
                        }
                    }
                    if (bc_graph != nullptr) {
                        cudaGraphLaunch(bc_graph, bc_stream);
                    } else {
                        emit_bc_step(bc_stream);
                    }
                } else {
                    cudaGraphLaunch(bc_graph, bc_stream);
                }

                if (first) {
                    cudaMemcpyAsync(h_stats, d_stats, sizeof(h_stats), cudaMemcpyDeviceToHost, bc_stream);
                    cudaStreamSynchronize(bc_stream);
                    res.init_loss = h_stats[1] > 0.0f ? h_stats[0] / h_stats[1] : 0.0;
                    first = false;
                }
                res.steps++;
            }
        }
        cudaMemcpyAsync(h_stats, d_stats, sizeof(h_stats), cudaMemcpyDeviceToHost, bc_stream);
        cudaStreamSynchronize(bc_stream);
        trained += (long)h_stats[2 + num_atns];
        res.loss = h_stats[1] > 0.0f ? (double)h_stats[0] / (double)h_stats[1] : 0.0;
        for (int h = 0; h < num_atns; h++) {
            res.acc[h] = h_stats[2 + num_atns] > 0.0f ? (double)h_stats[2 + h] / (double)h_stats[2 + num_atns] : 0.0;
        }
    }
    cudaStreamSynchronize(bc_stream);
    if (bc_graph) cudaGraphExecDestroy(bc_graph);
    cudaStreamDestroy(bc_stream);
    double loop_s = wall_clock() - t_loop0;
    res.wall_s = wall_clock() - t0;

    // Restore PPO lr, clear Muon momentum, optionally refresh the KL anchor
    if (pufferl.muon.lr_ptr) cudaMemcpy(pufferl.muon.lr_ptr, &saved_lr, sizeof(float), cudaMemcpyHostToDevice);
    cudaFreeHost(p_row_start);
    cudaFreeHost(p_row_len);
    cudaFreeHost(p_inv_sw);
    cudaFree(d_inv_sum_w);
    cudaMemset(pufferl.muon.mb_puf.data, 0, numel(pufferl.muon.mb_puf.shape) * sizeof(float));
    if (snapshot_anchor && pufferl.ref_kl_enabled) snapshot_ref_weights_impl(pufferl);

    cudaFree(d_obs); cudaFree(d_act); cudaFree(d_w); cudaFree(d_mb_act); cudaFree(d_mb_w);
    cudaFree(d_stats); cudaFree(d_row_start); cudaFree(d_row_len);
    res.eps = (int)n_eps;
    res.total_frames = (long)frames;
    res.trained_frames = trained;
    res.num_atns = num_atns;
    res.frames_per_s = loop_s > 0.0 ? (double)trained / loop_s : 0.0;  // excludes file load + upload
    return res;
}

#endif // PUFFERLIB_BC_CU
