// NMMO3 CUDA encoder: multihot, cuDNN conv, embedding, concat, projection
// Included by pufferlib.cu — requires precision_t, PrecisionTensor, Allocator, puf_mm, etc.

#include "cudnn_conv2d.cu"

// ---- NMMO3 constants ----

static constexpr int N3_MAP_H = 11, N3_MAP_W = 15, N3_NFEAT = 10;
static constexpr int N3_MULTIHOT = 59;
static constexpr int N3_MAP_SIZE = N3_MAP_H * N3_MAP_W * N3_NFEAT;
static constexpr int N3_PLAYER = 47, N3_REWARD = 10;
static constexpr int N3_EMBED_DIM = 32, N3_EMBED_VOCAB = 128;
static constexpr int N3_PLAYER_EMBED = N3_PLAYER * N3_EMBED_DIM;
static constexpr int N3_C1_IC = 59, N3_C1_OC = 128, N3_C1_K = 5, N3_C1_S = 3;
static constexpr int N3_C1_OH = 3, N3_C1_OW = 4;
static constexpr int N3_C2_IC = 128, N3_C2_OC = 128, N3_C2_K = 3, N3_C2_S = 1;
static constexpr int N3_C2_OH = 1, N3_C2_OW = 2;
static constexpr int N3_CONV_FLAT = N3_C2_OC * N3_C2_OH * N3_C2_OW;
static constexpr int N3_CONCAT = N3_CONV_FLAT + N3_PLAYER_EMBED + N3_PLAYER + N3_REWARD;

__constant__ int N3_OFFSETS[10] = {0, 4, 8, 25, 30, 33, 38, 43, 48, 55};

static cudnnDataType_t n3_cudnn_dtype() {
    return (PRECISION_SIZE == 2) ? CUDNN_DATA_BFLOAT16 : CUDNN_DATA_FLOAT;
}

// ---- NMMO3 kernels ----

__global__ void n3_multihot_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ obs, int B, int obs_size) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * N3_MAP_H * N3_MAP_W) return;
    int b = idx / (N3_MAP_H * N3_MAP_W), rem = idx % (N3_MAP_H * N3_MAP_W);
    int h = rem / N3_MAP_W, w = rem % N3_MAP_W;
    const precision_t* src = obs + b * obs_size + (h * N3_MAP_W + w) * N3_NFEAT;
    precision_t* dst = out + b * N3_MULTIHOT * N3_MAP_H * N3_MAP_W;
    for (int f = 0; f < N3_NFEAT; f++)
        dst[(N3_OFFSETS[f] + (int)to_float(src[f])) * N3_MAP_H * N3_MAP_W + h * N3_MAP_W + w] = from_float(1.0f);
}

__global__ void n3_embedding_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ obs,
    const precision_t* __restrict__ embed_w, int B, int obs_size) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * N3_PLAYER) return;
    int b = idx / N3_PLAYER, f = idx % N3_PLAYER;
    int val = (int)to_float(obs[b * obs_size + N3_MAP_SIZE + f]);
    const precision_t* src = embed_w + val * N3_EMBED_DIM;
    precision_t* dst = out + b * N3_PLAYER_EMBED + f * N3_EMBED_DIM;
    for (int d = 0; d < N3_EMBED_DIM; d++) dst[d] = src[d];
}

__global__ void n3_concat_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ conv_flat,
    const precision_t* __restrict__ embed, const precision_t* __restrict__ obs,
    int B, int obs_size) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * N3_CONCAT) return;
    int b = idx / N3_CONCAT, c = idx % N3_CONCAT;
    precision_t val;
    if (c < N3_CONV_FLAT) {
        int oc = c / (N3_C2_OH * N3_C2_OW), r = c % (N3_C2_OH * N3_C2_OW);
        int oh = r / N3_C2_OW, ow = r % N3_C2_OW;
        val = conv_flat[b * N3_CONV_FLAT + oc * N3_C2_OH * N3_C2_OW + oh * N3_C2_OW + ow];
    } else if (c < N3_CONV_FLAT + N3_PLAYER_EMBED)
        val = embed[b * N3_PLAYER_EMBED + (c - N3_CONV_FLAT)];
    else if (c < N3_CONV_FLAT + N3_PLAYER_EMBED + N3_PLAYER)
        val = obs[b * obs_size + N3_MAP_SIZE + (c - N3_CONV_FLAT - N3_PLAYER_EMBED)];
    else
        val = obs[b * obs_size + obs_size - N3_REWARD + (c - N3_CONV_FLAT - N3_PLAYER_EMBED - N3_PLAYER)];
    out[idx] = val;
}

__global__ void n3_bias_relu_kernel(
    precision_t* __restrict__ data, const precision_t* __restrict__ bias, int total, int dim) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= total) return;
    data[idx] = from_float(fmaxf(0.0f, to_float(data[idx]) + to_float(bias[idx % dim])));
}

__global__ void n3_relu_backward_kernel(
    precision_t* __restrict__ grad, const precision_t* __restrict__ out, int total) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= total) return;
    if (to_float(out[idx]) <= 0.0f) grad[idx] = from_float(0.0f);
}


__global__ void bias_grad_kernel(
    precision_t* __restrict__ bgrad, const precision_t* __restrict__ grad, int N, int dim) {
    int d = blockIdx.x;
    if (d >= dim) return;
    float sum = 0.0f;
    for (int i = threadIdx.x; i < N; i += blockDim.x)
        sum += to_float(grad[(int64_t)i * dim + d]);
    for (int offset = 16; offset > 0; offset >>= 1)
        sum += __shfl_down_sync(0xffffffff, sum, offset);
    __shared__ float sdata[32];
    int lane = threadIdx.x % 32, warp = threadIdx.x / 32;
    if (lane == 0) sdata[warp] = sum;
    __syncthreads();
    if (warp == 0) {
        sum = (lane < (blockDim.x + 31) / 32) ? sdata[lane] : 0.0f;
        for (int offset = 16; offset > 0; offset >>= 1)
            sum += __shfl_down_sync(0xffffffff, sum, offset);
        if (lane == 0) bgrad[d] = from_float(sum);
    }
}

// NCHW bias grad: sum over (B, OH, OW) for each OC channel
__global__ void n3_conv_bias_grad_nchw(
    precision_t* __restrict__ bgrad, const precision_t* __restrict__ grad,
    int B, int OC, int spatial) {
    int oc = blockIdx.x;
    if (oc >= OC) return;
    float sum = 0.0f;
    int total = B * spatial;
    for (int i = threadIdx.x; i < total; i += blockDim.x) {
        int b = i / spatial, s = i % spatial;
        sum += to_float(grad[b * OC * spatial + oc * spatial + s]);
    }
    for (int offset = 16; offset > 0; offset >>= 1)
        sum += __shfl_down_sync(0xffffffff, sum, offset);
    __shared__ float sdata[32];
    int lane = threadIdx.x % 32, warp = threadIdx.x / 32;
    if (lane == 0) sdata[warp] = sum;
    __syncthreads();
    if (warp == 0) {
        sum = (lane < (blockDim.x + 31) / 32) ? sdata[lane] : 0.0f;
        for (int offset = 16; offset > 0; offset >>= 1)
            sum += __shfl_down_sync(0xffffffff, sum, offset);
        if (lane == 0) bgrad[oc] = from_float(sum);
    }
}

__global__ void n3_concat_backward_conv_kernel(
    precision_t* __restrict__ conv_grad, const precision_t* __restrict__ concat_grad, int B) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * N3_CONV_FLAT) return;
    int b = idx / N3_CONV_FLAT, c = idx % N3_CONV_FLAT;
    conv_grad[b * N3_CONV_FLAT + c] = concat_grad[b * N3_CONCAT + c];
}

// Embedding backward: scatter-add grad from concat_grad's player_embed region
// into embed_wgrad (float accumulation buffer).
// Each (b, f) looked up row obs[b, MAP_SIZE+f] from the table.
__global__ void n3_embedding_backward_kernel(
    float* __restrict__ embed_wgrad_f,
    const precision_t* __restrict__ concat_grad,
    const precision_t* __restrict__ obs,
    int B, int obs_size) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * N3_PLAYER * N3_EMBED_DIM) return;
    int b = idx / (N3_PLAYER * N3_EMBED_DIM);
    int rem = idx % (N3_PLAYER * N3_EMBED_DIM);
    int f = rem / N3_EMBED_DIM;
    int d = rem % N3_EMBED_DIM;
    int val = (int)to_float(obs[b * obs_size + N3_MAP_SIZE + f]);
    float g = to_float(concat_grad[b * N3_CONCAT + N3_CONV_FLAT + f * N3_EMBED_DIM + d]);
    atomicAdd(&embed_wgrad_f[val * N3_EMBED_DIM + d], g);
}

// Cast float buffer to precision_t
__global__ void n3_float_to_precision_kernel(
    precision_t* __restrict__ dst, const float* __restrict__ src, int n) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) dst[idx] = from_float(src[idx]);
}

// ---- atomicAdd for precision_t ----
#ifdef PRECISION_FLOAT
__device__ __forceinline__ void atomicAdd_precision(precision_t* addr, precision_t val) {
    atomicAdd(addr, val);
}
#else
__device__ __forceinline__ void atomicAdd_precision(precision_t* addr, precision_t val) {
    // bf16 atomicAdd via CAS on enclosing 32-bit word
    unsigned int* addr_u32 = (unsigned int*)((size_t)addr & ~2ULL);
    bool is_high = ((size_t)addr & 2) != 0;
    unsigned int old_u32 = *addr_u32, assumed;
    do {
        assumed = old_u32;
        __nv_bfloat16* pair = (__nv_bfloat16*)&old_u32;
        float sum = __bfloat162float(pair[is_high]) + __bfloat162float(val);
        unsigned int new_u32 = assumed;
        ((__nv_bfloat16*)&new_u32)[is_high] = __float2bfloat16(sum);
        old_u32 = atomicCAS(addr_u32, assumed, new_u32);
    } while (old_u32 != assumed);
}
#endif

// ---- NCHW bias kernels for im2col conv path ----

__global__ void conv_bias_kernel(precision_t* __restrict__ data,
        const precision_t* __restrict__ bias, int B, int OC, int spatial) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * OC * spatial;
    if (idx >= total) return;
    int oc = (idx / spatial) % OC;
    data[idx] = from_float(to_float(data[idx]) + to_float(bias[oc]));
}

__global__ void conv_bias_relu_kernel(precision_t* __restrict__ data,
        const precision_t* __restrict__ bias, int B, int OC, int spatial) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * OC * spatial;
    if (idx >= total) return;
    int oc = (idx / spatial) % OC;
    data[idx] = from_float(fmaxf(0.0f, to_float(data[idx]) + to_float(bias[oc])));
}

// ---- im2col + cuBLAS conv (no cuDNN) ----
// NCHW layout throughout. Weight stored as (OC, IC*K*K).
// im2col produces (B*OH*OW, IC*K*K), matmul with W^T gives (B*OH*OW, OC),
// then reshape to NCHW (B, OC, OH, OW).

__global__ void im2col_kernel(
    const precision_t* __restrict__ input, precision_t* __restrict__ col,
    int B, int IC, int IH, int IW, int K, int S, int OH, int OW
) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * OH * OW * IC * K * K;
    if (idx >= total) return;
    int col_w = IC * K * K;
    int row = idx / col_w;
    int c = idx % col_w;
    int b = row / (OH * OW);
    int rem = row % (OH * OW);
    int oh = rem / OW, ow = rem % OW;
    int ic = c / (K * K), kk = c % (K * K);
    int kh = kk / K, kw = kk % K;
    int ih = oh * S + kh, iw = ow * S + kw;
    col[idx] = input[b * IC * IH * IW + ic * IH * IW + ih * IW + iw];
}

// Backward: col2im — input-centric gather to avoid atomics.
// Each thread owns one (b, ic, ih, iw) element and sums contributions from all
// (oh, ow, kh, kw) patches that map to it.
__global__ void col2im_kernel(
    const precision_t* __restrict__ col, precision_t* __restrict__ grad_input,
    int B, int IC, int IH, int IW, int K, int S, int OH, int OW
) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * IC * IH * IW;
    if (idx >= total) return;
    int iw = idx % IW;
    int ih = (idx / IW) % IH;
    int ic = (idx / (IW * IH)) % IC;
    int b  = idx / (IW * IH * IC);
    float sum = 0.0f;
    for (int kh = 0; kh < K; kh++) {
        int ih_off = ih - kh;
        if (ih_off < 0 || ih_off % S != 0) continue;
        int oh = ih_off / S;
        if (oh >= OH) continue;
        for (int kw = 0; kw < K; kw++) {
            int iw_off = iw - kw;
            if (iw_off < 0 || iw_off % S != 0) continue;
            int ow = iw_off / S;
            if (ow >= OW) continue;
            int col_idx = (b * OH * OW + oh * OW + ow) * (IC * K * K) + ic * K * K + kh * K + kw;
            sum += to_float(col[col_idx]);
        }
    }
    grad_input[idx] = from_float(sum);
}

// Transpose (B, OC, OH, OW) -> (B*OH*OW, OC)  [NCHW to row-major spatial-first]
__global__ void nchw_to_rows_kernel(
    const precision_t* __restrict__ src, precision_t* __restrict__ dst,
    int B, int OC, int spatial
) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * OC * spatial;
    if (idx >= total) return;
    int b = idx / (OC * spatial);
    int oc = (idx / spatial) % OC;
    int s = idx % spatial;
    dst[(b * spatial + s) * OC + oc] = src[idx];
}

// Transpose (B*OH*OW, OC) -> (B, OC, OH, OW)  [row-major spatial-first to NCHW]
__global__ void rows_to_nchw_kernel(
    const precision_t* __restrict__ src, precision_t* __restrict__ dst,
    int B, int OC, int spatial
) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * OC * spatial;
    if (idx >= total) return;
    int b = idx / (OC * spatial);
    int oc = (idx / spatial) % OC;
    int s = idx % spatial;
    dst[idx] = src[(b * spatial + s) * OC + oc];
}

// Forward: im2col conv + bias + optional relu. All NCHW.
// col_buf: pre-allocated (max_B * OH * OW, IC * K * K)
// mm_buf:  pre-allocated (max_B * OH * OW, OC)  — row-major (spatial-first)
static void gemm_conv_forward(
    PrecisionTensor* weight, PrecisionTensor* bias,
    precision_t* input, precision_t* output,
    precision_t* col_buf, precision_t* mm_buf,
    int B, int IC, int IH, int IW, int OC, int K, int S, int OH, int OW,
    bool relu, cudaStream_t stream
) {
    int col_rows = B * OH * OW;
    int col_cols = IC * K * K;
    int total_col = col_rows * col_cols;
    int total_out = B * OC * OH * OW;

    // im2col: input NCHW -> col (B*OH*OW, IC*K*K)
    im2col_kernel<<<grid_size(total_col), BLOCK_SIZE, 0, stream>>>(
        input, col_buf, B, IC, IH, IW, K, S, OH, OW);

    // matmul: col (B*OH*OW, IC*K*K) @ W^T (IC*K*K, OC) = mm_buf (B*OH*OW, OC)
    PrecisionTensor col_t = {.data = col_buf, .shape = {col_rows, col_cols}};
    PrecisionTensor mm_t  = {.data = mm_buf,  .shape = {col_rows, OC}};
    puf_mm(&col_t, weight, &mm_t, stream);

    // transpose (B*OH*OW, OC) -> (B, OC, OH, OW) NCHW + bias + relu
    int spatial = OH * OW;
    rows_to_nchw_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
        mm_buf, output, B, OC, spatial);
    if (relu) {
        conv_bias_relu_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
            output, bias->data, B, OC, spatial);
    } else {
        conv_bias_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
            output, bias->data, B, OC, spatial);
    }
}

// Backward: weight grad + optional input grad via im2col/col2im + cuBLAS.
// grad_output is NCHW (B, OC, OH, OW). saved_input is NCHW.
// Caller handles relu backward and bias grad (same as cuDNN path).
static void gemm_conv_backward(
    PrecisionTensor* weight,
    precision_t* saved_input, precision_t* grad_output,
    precision_t* wgrad, precision_t* input_grad,
    precision_t* col_buf, precision_t* mm_buf,
    int B, int IC, int IH, int IW, int OC, int K, int S, int OH, int OW,
    cudaStream_t stream
) {
    int col_rows = B * OH * OW;
    int col_cols = IC * K * K;
    int total_col = col_rows * col_cols;
    int total_out = B * OC * OH * OW;
    int spatial = OH * OW;

    // Transpose grad_output NCHW -> (B*OH*OW, OC)
    nchw_to_rows_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
        grad_output, mm_buf, B, OC, spatial);

    // im2col of saved_input
    im2col_kernel<<<grid_size(total_col), BLOCK_SIZE, 0, stream>>>(
        saved_input, col_buf, B, IC, IH, IW, K, S, OH, OW);

    // Weight grad: mm_buf^T (OC, B*OH*OW) @ col_buf (B*OH*OW, IC*K*K) = wgrad (OC, IC*K*K)
    PrecisionTensor mm_t  = {.data = mm_buf,  .shape = {col_rows, OC}};
    PrecisionTensor col_t = {.data = col_buf, .shape = {col_rows, col_cols}};
    PrecisionTensor wg_t  = {.data = wgrad,   .shape = {OC, col_cols}};
    puf_mm_tn(&mm_t, &col_t, &wg_t, stream);

    // Input grad (optional): mm_buf (B*OH*OW, OC) @ weight (OC, IC*K*K) = col_grad (B*OH*OW, IC*K*K)
    if (input_grad) {
        puf_mm_nn(&mm_t, weight, &col_t, stream);  // reuse col_buf as col_grad
        col2im_kernel<<<grid_size(B * IC * IH * IW), BLOCK_SIZE, 0, stream>>>(
            col_buf, input_grad, B, IC, IH, IW, K, S, OH, OW);
    }
}

// ---- NMMO3 encoder structs ----

struct NMMO3EncoderWeights {
    ConvWeights conv1, conv2;
    PrecisionTensor embed_w, proj_w, proj_b;
    int obs_size, hidden;
};

struct NMMO3EncoderActivations {
    ConvActivations conv1, conv2;
    PrecisionTensor col1, mm1, col2, mm2;  // im2col + matmul scratch buffers
    PrecisionTensor multihot, embed_out, concat, out, saved_obs;
    PrecisionTensor embed_wgrad, proj_wgrad, proj_bgrad;
    FloatTensor embed_wgrad_f;  // float accumulation buffer for scatter-add
};

static NMMO3EncoderWeights* nmmo3_encoder_create(int obs_size, int hidden) {
    NMMO3EncoderWeights* ew = (NMMO3EncoderWeights*)calloc(1, sizeof(NMMO3EncoderWeights));
    ew->obs_size = obs_size; ew->hidden = hidden;
    conv_init(&ew->conv1, N3_C1_IC, N3_C1_OC, N3_C1_K, N3_C1_S, N3_MAP_H, N3_MAP_W, true);
    conv_init(&ew->conv2, N3_C2_IC, N3_C2_OC, N3_C2_K, N3_C2_S, N3_C1_OH, N3_C1_OW, false);
    return ew;
}

// ---- NMMO3 encoder interface ----

static PrecisionTensor nmmo3_encoder_forward(void* w, void* activations, PrecisionTensor input, cudaStream_t stream) {
    NMMO3EncoderWeights* ew = (NMMO3EncoderWeights*)w;
    NMMO3EncoderActivations* a = (NMMO3EncoderActivations*)activations;
    int B = input.shape[0];

    if (a->saved_obs.data) puf_copy(&a->saved_obs, &input, stream);

    cudaMemsetAsync(a->multihot.data, 0, (int64_t)B * N3_MULTIHOT * N3_MAP_H * N3_MAP_W * sizeof(precision_t), stream);
    n3_multihot_kernel<<<grid_size(B * N3_MAP_H * N3_MAP_W), BLOCK_SIZE, 0, stream>>>(
        a->multihot.data, input.data, B, ew->obs_size);

    gemm_conv_forward(&ew->conv1.w, &ew->conv1.b, a->multihot.data, a->conv1.out.data,
        a->col1.data, a->mm1.data, B, N3_C1_IC, N3_MAP_H, N3_MAP_W,
        N3_C1_OC, N3_C1_K, N3_C1_S, N3_C1_OH, N3_C1_OW, true, stream);
    if (a->conv1.saved_input.data)
        cudaMemcpyAsync(a->conv1.saved_input.data, a->multihot.data,
            (int64_t)B * N3_C1_IC * N3_MAP_H * N3_MAP_W * sizeof(precision_t), cudaMemcpyDeviceToDevice, stream);
    gemm_conv_forward(&ew->conv2.w, &ew->conv2.b, a->conv1.out.data, a->conv2.out.data,
        a->col2.data, a->mm2.data, B, N3_C2_IC, N3_C1_OH, N3_C1_OW,
        N3_C2_OC, N3_C2_K, N3_C2_S, N3_C2_OH, N3_C2_OW, false, stream);
    if (a->conv2.saved_input.data)
        cudaMemcpyAsync(a->conv2.saved_input.data, a->conv1.out.data,
            (int64_t)B * N3_C2_IC * N3_C1_OH * N3_C1_OW * sizeof(precision_t), cudaMemcpyDeviceToDevice, stream);

    n3_embedding_kernel<<<grid_size(B * N3_PLAYER), BLOCK_SIZE, 0, stream>>>(
        a->embed_out.data, input.data, ew->embed_w.data, B, ew->obs_size);
    n3_concat_kernel<<<grid_size(B * N3_CONCAT), BLOCK_SIZE, 0, stream>>>(
        a->concat.data, a->conv2.out.data, a->embed_out.data, input.data, B, ew->obs_size);

    puf_mm(&a->concat, &ew->proj_w, &a->out, stream);
    n3_bias_relu_kernel<<<grid_size(B * ew->hidden), BLOCK_SIZE, 0, stream>>>(
        a->out.data, ew->proj_b.data, B * ew->hidden, ew->hidden);
    return a->out;
}

static void nmmo3_encoder_backward(void* w, void* activations, PrecisionTensor grad, cudaStream_t stream) {
    NMMO3EncoderWeights* ew = (NMMO3EncoderWeights*)w;
    NMMO3EncoderActivations* a = (NMMO3EncoderActivations*)activations;
    int B = grad.shape[0], H = ew->hidden;

    n3_relu_backward_kernel<<<grid_size(B * H), BLOCK_SIZE, 0, stream>>>(
        grad.data, a->out.data, B * H);
    bias_grad_kernel<<<H, 256, 0, stream>>>(
        a->proj_bgrad.data, grad.data, B, H);
    puf_mm_tn(&grad, &a->concat, &a->proj_wgrad, stream);

    PrecisionTensor grad_concat = {.data = a->concat.data, .shape = {B, N3_CONCAT}};
    puf_mm_nn(&grad, &ew->proj_w, &grad_concat, stream);

    n3_concat_backward_conv_kernel<<<grid_size(B * N3_CONV_FLAT), BLOCK_SIZE, 0, stream>>>(
        a->conv2.grad.data, grad_concat.data, B);

    n3_conv_bias_grad_nchw<<<ew->conv2.OC, 256, 0, stream>>>(
        a->conv2.bgrad.data, a->conv2.grad.data,
        B, ew->conv2.OC, ew->conv2.OH * ew->conv2.OW);
    gemm_conv_backward(&ew->conv2.w, a->conv2.saved_input.data, a->conv2.grad.data,
        a->conv2.wgrad.data, a->conv1.grad.data,
        a->col2.data, a->mm2.data, B, N3_C2_IC, N3_C1_OH, N3_C1_OW,
        N3_C2_OC, N3_C2_K, N3_C2_S, N3_C2_OH, N3_C2_OW, stream);

    n3_relu_backward_kernel<<<grid_size(B * ew->conv1.OC * ew->conv1.OH * ew->conv1.OW), BLOCK_SIZE, 0, stream>>>(
        a->conv1.grad.data, a->conv1.out.data,
        B * ew->conv1.OC * ew->conv1.OH * ew->conv1.OW);
    n3_conv_bias_grad_nchw<<<ew->conv1.OC, 256, 0, stream>>>(
        a->conv1.bgrad.data, a->conv1.grad.data,
        B, ew->conv1.OC, ew->conv1.OH * ew->conv1.OW);
    gemm_conv_backward(&ew->conv1.w, a->conv1.saved_input.data, a->conv1.grad.data,
        a->conv1.wgrad.data, NULL,
        a->col1.data, a->mm1.data, B, N3_C1_IC, N3_MAP_H, N3_MAP_W,
        N3_C1_OC, N3_C1_K, N3_C1_S, N3_C1_OH, N3_C1_OW, stream);

    // Embedding backward: scatter-add from concat gradient into float buffer, then cast
    int embed_n = N3_EMBED_VOCAB * N3_EMBED_DIM;
    cudaMemsetAsync(a->embed_wgrad_f.data, 0, embed_n * sizeof(float), stream);
    n3_embedding_backward_kernel<<<grid_size(B * N3_PLAYER * N3_EMBED_DIM), BLOCK_SIZE, 0, stream>>>(
        a->embed_wgrad_f.data, grad_concat.data, a->saved_obs.data, B, ew->obs_size);
    n3_float_to_precision_kernel<<<grid_size(embed_n), BLOCK_SIZE, 0, stream>>>(
        a->embed_wgrad.data, a->embed_wgrad_f.data, embed_n);
}

static void nmmo3_encoder_init_weights(void* w, uint64_t* seed, cudaStream_t stream) {
    NMMO3EncoderWeights* ew = (NMMO3EncoderWeights*)w;
    conv_init_weights(&ew->conv1, seed, stream);
    conv_init_weights(&ew->conv2, seed, stream);
    auto init2d = [&](PrecisionTensor& t, int rows, int cols, float gain) {
        PrecisionTensor wt = {.data = t.data, .shape = {rows, cols}};
        puf_kaiming_init(&wt, gain, (*seed)++, stream);
    };
    puf_normal_init(&ew->embed_w, 1.0f, (*seed)++, stream);
    init2d(ew->proj_w, ew->hidden, N3_CONCAT, 1.0f);
    cudaMemsetAsync(ew->proj_b.data, 0, numel(ew->proj_b.shape) * sizeof(precision_t), stream);
}

static void nmmo3_encoder_reg_params(void* w, Allocator* alloc) {
    NMMO3EncoderWeights* ew = (NMMO3EncoderWeights*)w;
    conv_reg_params(&ew->conv1, alloc);
    conv_reg_params(&ew->conv2, alloc);
    ew->embed_w = {.shape = {N3_EMBED_VOCAB, N3_EMBED_DIM}};
    ew->proj_w  = {.shape = {ew->hidden, N3_CONCAT}};
    ew->proj_b  = {.shape = {ew->hidden}};
    alloc_register(alloc,&ew->embed_w);
    alloc_register(alloc,&ew->proj_w);  alloc_register(alloc,&ew->proj_b);
}

static void nmmo3_encoder_reg_train(void* w, void* activations, Allocator* acts, Allocator* grads, int B_TT) {
    NMMO3EncoderWeights* ew = (NMMO3EncoderWeights*)w;
    NMMO3EncoderActivations* a = (NMMO3EncoderActivations*)activations;
    *a = {};
    a->multihot = {.shape = {B_TT, N3_MULTIHOT * N3_MAP_H * N3_MAP_W}};
    alloc_register(acts,&a->multihot);
    // Conv1 buffers
    a->conv1.out         = {.shape = {B_TT * N3_C1_OC * N3_C1_OH * N3_C1_OW}};
    a->conv1.grad        = {.shape = {B_TT * N3_C1_OC * N3_C1_OH * N3_C1_OW}};
    a->conv1.saved_input = {.shape = {B_TT * N3_C1_IC * N3_MAP_H * N3_MAP_W}};
    a->conv1.wgrad       = {.shape = {N3_C1_OC, N3_C1_IC * N3_C1_K * N3_C1_K}};
    a->conv1.bgrad       = {.shape = {N3_C1_OC}};
    alloc_register(acts,&a->conv1.out); alloc_register(acts,&a->conv1.grad); alloc_register(acts,&a->conv1.saved_input);
    alloc_register(grads,&a->conv1.wgrad); alloc_register(grads,&a->conv1.bgrad);
    a->col1 = {.shape = {B_TT * N3_C1_OH * N3_C1_OW, N3_C1_IC * N3_C1_K * N3_C1_K}};
    a->mm1  = {.shape = {B_TT * N3_C1_OH * N3_C1_OW, N3_C1_OC}};
    alloc_register(acts,&a->col1); alloc_register(acts,&a->mm1);
    // Conv2 buffers
    a->conv2.out         = {.shape = {B_TT * N3_C2_OC * N3_C2_OH * N3_C2_OW}};
    a->conv2.grad        = {.shape = {B_TT * N3_C2_OC * N3_C2_OH * N3_C2_OW}};
    a->conv2.saved_input = {.shape = {B_TT * N3_C2_IC * N3_C1_OH * N3_C1_OW}};
    a->conv2.wgrad       = {.shape = {N3_C2_OC, N3_C2_IC * N3_C2_K * N3_C2_K}};
    a->conv2.bgrad       = {.shape = {N3_C2_OC}};
    alloc_register(acts,&a->conv2.out); alloc_register(acts,&a->conv2.grad); alloc_register(acts,&a->conv2.saved_input);
    alloc_register(grads,&a->conv2.wgrad); alloc_register(grads,&a->conv2.bgrad);
    a->col2 = {.shape = {B_TT * N3_C2_OH * N3_C2_OW, N3_C2_IC * N3_C2_K * N3_C2_K}};
    a->mm2  = {.shape = {B_TT * N3_C2_OH * N3_C2_OW, N3_C2_OC}};
    alloc_register(acts,&a->col2); alloc_register(acts,&a->mm2);
    a->embed_out = {.shape = {B_TT, N3_PLAYER_EMBED}};
    a->concat    = {.shape = {B_TT, N3_CONCAT}};
    a->out       = {.shape = {B_TT, ew->hidden}};
    a->saved_obs = {.shape = {B_TT, ew->obs_size}};
    alloc_register(acts,&a->embed_out); alloc_register(acts,&a->concat);
    alloc_register(acts,&a->out);       alloc_register(acts,&a->saved_obs);
    a->embed_wgrad = {.shape = {N3_EMBED_VOCAB, N3_EMBED_DIM}};
    a->embed_wgrad_f = {.shape = {N3_EMBED_VOCAB, N3_EMBED_DIM}};
    a->proj_wgrad  = {.shape = {ew->hidden, N3_CONCAT}};
    a->proj_bgrad  = {.shape = {ew->hidden}};
    alloc_register(grads,&a->embed_wgrad);
    alloc_register(acts,&a->embed_wgrad_f);
    alloc_register(grads,&a->proj_wgrad);  alloc_register(grads,&a->proj_bgrad);
}

static void nmmo3_encoder_reg_rollout(void* w, void* activations, Allocator* alloc, int B) {
    NMMO3EncoderWeights* ew = (NMMO3EncoderWeights*)w;
    NMMO3EncoderActivations* a = (NMMO3EncoderActivations*)activations;
    a->multihot = {.shape = {B, N3_MULTIHOT * N3_MAP_H * N3_MAP_W}};
    alloc_register(alloc,&a->multihot);
    a->conv1.out = {.shape = {B * N3_C1_OC * N3_C1_OH * N3_C1_OW}};
    alloc_register(alloc,&a->conv1.out);
    a->col1 = {.shape = {B * N3_C1_OH * N3_C1_OW, N3_C1_IC * N3_C1_K * N3_C1_K}};
    a->mm1  = {.shape = {B * N3_C1_OH * N3_C1_OW, N3_C1_OC}};
    alloc_register(alloc,&a->col1); alloc_register(alloc,&a->mm1);
    a->conv2.out = {.shape = {B * N3_C2_OC * N3_C2_OH * N3_C2_OW}};
    alloc_register(alloc,&a->conv2.out);
    a->col2 = {.shape = {B * N3_C2_OH * N3_C2_OW, N3_C2_IC * N3_C2_K * N3_C2_K}};
    a->mm2  = {.shape = {B * N3_C2_OH * N3_C2_OW, N3_C2_OC}};
    alloc_register(alloc,&a->col2); alloc_register(alloc,&a->mm2);
    a->embed_out = {.shape = {B, N3_PLAYER_EMBED}};
    a->concat    = {.shape = {B, N3_CONCAT}};
    a->out       = {.shape = {B, ew->hidden}};
    alloc_register(alloc,&a->embed_out); alloc_register(alloc,&a->concat); alloc_register(alloc,&a->out);
}

static void* nmmo3_encoder_create_weights(void* self) {
    Encoder* e = (Encoder*)self;
    return nmmo3_encoder_create(e->in_dim, e->out_dim);
}
static void nmmo3_encoder_free_weights(void* weights) { free(weights); }
static void nmmo3_encoder_free_activations(void* activations) { free(activations); }

// ============================================================================
// NSMBW Hybrid Encoder: cuDNN Conv2D (24x32 tiles) + Vec/Semantic/Profile MLP
// ============================================================================

static constexpr int NM_H = 24, NM_W = 32, NM_TILE_N = 768, NM_TILE_CH = 8;
static constexpr int NM_C1_OC = 32, NM_C1_OH = 24, NM_C1_OW = 32;
static constexpr int NM_C2_OC = 64, NM_C2_OH = 12, NM_C2_OW = 16;
static constexpr int NM_C3_OC = 64, NM_C3_OH = 6,  NM_C3_OW = 8;
static constexpr int NM_CONV_FLAT = NM_C3_OC * NM_C3_OH * NM_C3_OW;  // 3072
static constexpr int NM_CONV_PROJ = 192;
static constexpr int NM_VEC_OFF   = 768;
static constexpr int NM_VEC_CONT  = 494;  // 30 Mario/global + 16*29 actor cont/sem
static constexpr int NM_K_ACT     = 16;
static constexpr int NM_PROF_OFF  = 1262;
static constexpr int NM_EMB_VOCAB = 1024;
static constexpr int NM_EMB_DIM   = 16;
static constexpr int NM_VEC_IN    = NM_VEC_CONT + NM_K_ACT * NM_EMB_DIM;  // 750
static constexpr int NM_VEC_PROJ  = 128;
static constexpr int NM_CONCAT    = NM_CONV_PROJ + NM_VEC_PROJ;           // 320

__global__ void nsmbw_tile_onehot_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ obs, int B, int obs_size) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * NM_TILE_N) return;
    int b = idx / NM_TILE_N;
    int i = idx % NM_TILE_N;
    int cls = (int)lrintf(to_float(obs[b * obs_size + i]));
    if (cls < 0) cls = 0;
    if (cls >= NM_TILE_CH) cls = NM_TILE_CH - 1;
    out[b * (NM_TILE_CH * NM_TILE_N) + cls * NM_TILE_N + i] = from_float(1.0f);
}

__global__ void nsmbw_vec_assemble_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ obs,
    const precision_t* __restrict__ embed_w, int B, int obs_size) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * NM_VEC_IN) return;
    int b = idx / NM_VEC_IN;
    int c = idx % NM_VEC_IN;
    if (c < NM_VEC_CONT) {
        out[idx] = obs[b * obs_size + NM_VEC_OFF + c];
    } else {
        int rem = c - NM_VEC_CONT;
        int k = rem / NM_EMB_DIM;
        int d = rem % NM_EMB_DIM;
        int pid = (int)lrintf(to_float(obs[b * obs_size + NM_PROF_OFF + k]));
        if (pid >= 0 && pid < NM_EMB_VOCAB) {
            out[idx] = embed_w[pid * NM_EMB_DIM + d];
        } else {
            out[idx] = from_float(0.0f);
        }
    }
}

__global__ void nsmbw_concat2_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ a,
    const precision_t* __restrict__ b_in, int B) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * NM_CONCAT) return;
    int row = idx / NM_CONCAT;
    int col = idx % NM_CONCAT;
    out[idx] = (col < NM_CONV_PROJ)
        ? a[row * NM_CONV_PROJ + col]
        : b_in[row * NM_VEC_PROJ + (col - NM_CONV_PROJ)];
}

__global__ void nsmbw_split2_kernel(
    precision_t* __restrict__ grad_a, precision_t* __restrict__ grad_b,
    const precision_t* __restrict__ grad_concat, int B) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * NM_CONCAT) return;
    int row = idx / NM_CONCAT;
    int col = idx % NM_CONCAT;
    if (col < NM_CONV_PROJ) {
        grad_a[row * NM_CONV_PROJ + col] = grad_concat[idx];
    } else {
        grad_b[row * NM_VEC_PROJ + (col - NM_CONV_PROJ)] = grad_concat[idx];
    }
}

__global__ void nsmbw_embed_backward_kernel(
    float* __restrict__ embed_wgrad_f, const precision_t* __restrict__ grad_vec_in,
    const precision_t* __restrict__ saved_obs, int B, int obs_size) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * NM_K_ACT * NM_EMB_DIM;
    if (idx >= total) return;
    int b = idx / (NM_K_ACT * NM_EMB_DIM);
    int rem = idx % (NM_K_ACT * NM_EMB_DIM);
    int k = rem / NM_EMB_DIM;
    int d = rem % NM_EMB_DIM;
    int pid = (int)lrintf(to_float(saved_obs[b * obs_size + NM_PROF_OFF + k]));
    if (pid >= 0 && pid < NM_EMB_VOCAB) {
        atomicAdd(&embed_wgrad_f[pid * NM_EMB_DIM + d],
                  to_float(grad_vec_in[b * NM_VEC_IN + NM_VEC_CONT + k * NM_EMB_DIM + d]));
    }
}

__global__ void nsmbw_f32_to_prec_kernel(
    precision_t* __restrict__ dst, const float* __restrict__ src, int n) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) dst[idx] = from_float(src[idx]);
}

static constexpr int NM_CONV_CHUNK = 1024;
static constexpr int NM_COL_ELEMS_PER_B = 24 * 32 * 8 * 9;   // 55,296 (same max for c1 & c2!)
static constexpr int NM_MM_ELEMS_PER_B  = 24 * 32 * 32;      // 24,576 (max for c1)

__global__ void im2col_pad_kernel(
    const precision_t* __restrict__ input, precision_t* __restrict__ col,
    int B, int IC, int IH, int IW, int K, int S, int P, int OH, int OW) {
    int col_cols = IC * K * K;
    int total = B * OH * OW * col_cols;
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= total) return;
    int c_idx = idx % col_cols;
    int row = idx / col_cols;
    int ow = row % OW;
    int oh = (row / OW) % OH;
    int b  = row / (OH * OW);
    int kw = c_idx % K;
    int kh = (c_idx / K) % K;
    int ic = c_idx / (K * K);
    int ih = oh * S + kh - P;
    int iw = ow * S + kw - P;
    if (ih >= 0 && ih < IH && iw >= 0 && iw < IW) {
        col[idx] = input[((b * IC + ic) * IH + ih) * IW + iw];
    } else {
        col[idx] = from_float(0.0f);
    }
}

__global__ void col2im_pad_kernel(
    const precision_t* __restrict__ col, precision_t* __restrict__ grad_input,
    int B, int IC, int IH, int IW, int K, int S, int P, int OH, int OW) {
    int total = B * IC * IH * IW;
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= total) return;
    int iw = idx % IW;
    int ih = (idx / IW) % IH;
    int ic = (idx / (IH * IW)) % IC;
    int b  = idx / (IC * IH * IW);
    int col_cols = IC * K * K;
    float sum = 0.0f;
    for (int kh = 0; kh < K; kh++) {
        int ih_off = ih + P - kh;
        if (ih_off < 0 || ih_off % S != 0) continue;
        int oh = ih_off / S;
        if (oh >= OH) continue;
        for (int kw = 0; kw < K; kw++) {
            int iw_off = iw + P - kw;
            if (iw_off < 0 || iw_off % S != 0) continue;
            int ow = iw_off / S;
            if (ow >= OW) continue;
            int col_idx = (b * OH * OW + oh * OW + ow) * col_cols + ic * K * K + kh * K + kw;
            sum += to_float(col[col_idx]);
        }
    }
    grad_input[idx] = from_float(sum);
}

static void nsmbw_gemm_conv_fwd(ConvWeights* cw, ConvActivations* ca,
        precision_t* input, precision_t* col_buf, precision_t* mm_buf,
        int B, cudaStream_t stream) {
    int IC = cw->IC, OC = cw->OC, K = cw->K, S = cw->S, P = cw->P;
    int IH = cw->IH, IW = cw->IW, OH = cw->OH, OW = cw->OW;
    int spatial = OH * OW;
    int col_cols = IC * K * K;
    int in_stride = IC * IH * IW;
    int out_stride = OC * spatial;

    if (ca->saved_input.data) {
        cudaMemcpyAsync(ca->saved_input.data, input,
            (int64_t)B * in_stride * sizeof(precision_t), cudaMemcpyDeviceToDevice, stream);
    }
    for (int b0 = 0; b0 < B; b0 += NM_CONV_CHUNK) {
        int bc = (B - b0 < NM_CONV_CHUNK) ? (B - b0) : NM_CONV_CHUNK;
        int col_rows = bc * spatial;
        int total_col = col_rows * col_cols;
        int total_out = bc * out_stride;
        precision_t* in_c  = input + (int64_t)b0 * in_stride;
        precision_t* out_c = ca->out.data + (int64_t)b0 * out_stride;

        im2col_pad_kernel<<<grid_size(total_col), BLOCK_SIZE, 0, stream>>>(
            in_c, col_buf, bc, IC, IH, IW, K, S, P, OH, OW);
        PrecisionTensor col_t = {.data = col_buf, .shape = {col_rows, col_cols}};
        PrecisionTensor mm_t  = {.data = mm_buf,  .shape = {col_rows, OC}};
        puf_mm(&col_t, &cw->w, &mm_t, stream);
        rows_to_nchw_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
            mm_buf, out_c, bc, OC, spatial);
        conv_bias_relu_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
            out_c, cw->b.data, bc, OC, spatial);
    }
}

static void nsmbw_gemm_conv_bwd(ConvWeights* cw, ConvActivations* ca,
        precision_t* input_grad, precision_t* col_buf, precision_t* mm_buf,
        int B, cudaStream_t stream) {
    int IC = cw->IC, OC = cw->OC, K = cw->K, S = cw->S, P = cw->P;
    int IH = cw->IH, IW = cw->IW, OH = cw->OH, OW = cw->OW;
    int spatial = OH * OW;
    int col_cols = IC * K * K;
    int in_stride = IC * IH * IW;
    int out_stride = OC * spatial;

    for (int b0 = 0; b0 < B; b0 += NM_CONV_CHUNK) {
        int bc = (B - b0 < NM_CONV_CHUNK) ? (B - b0) : NM_CONV_CHUNK;
        int col_rows = bc * spatial;
        int total_col = col_rows * col_cols;
        int total_out = bc * out_stride;
        precision_t* in_c  = ca->saved_input.data + (int64_t)b0 * in_stride;
        precision_t* go_c  = ca->grad.data + (int64_t)b0 * out_stride;

        nchw_to_rows_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
            go_c, mm_buf, bc, OC, spatial);
        im2col_pad_kernel<<<grid_size(total_col), BLOCK_SIZE, 0, stream>>>(
            in_c, col_buf, bc, IC, IH, IW, K, S, P, OH, OW);

        float beta = (b0 == 0) ? 0.0f : 1.0f;
        cublasGemmExDense(CUBLAS_OP_T, CUBLAS_OP_N, OC, col_cols, col_rows,
            mm_buf, col_buf, ca->wgrad.data, stream, 1.0f, beta);

        if (input_grad) {
            PrecisionTensor mm_t  = {.data = mm_buf,  .shape = {col_rows, OC}};
            PrecisionTensor col_t = {.data = col_buf, .shape = {col_rows, col_cols}};
            puf_mm_nn(&mm_t, &cw->w, &col_t, stream);
            col2im_pad_kernel<<<grid_size(bc * in_stride), BLOCK_SIZE, 0, stream>>>(
                col_buf, input_grad + (int64_t)b0 * in_stride,
                bc, IC, IH, IW, K, S, P, OH, OW);
        }
    }
}

struct NSMBWEncoderWeights {
    ConvWeights conv1, conv2, conv3;
    PrecisionTensor conv_proj_w, conv_proj_b;
    PrecisionTensor embed_w;
    PrecisionTensor vec_w, vec_b;
    PrecisionTensor trunk_w, trunk_b;
    int obs_size, hidden;
};

struct NSMBWEncoderActivations {
    ConvActivations conv1, conv2, conv3;
    PrecisionTensor col_buf, mm_buf;  // shared chunked im2col/GEMM scratch (<=163 MB)
    PrecisionTensor tile_oh, conv_proj, vec_in, vec_proj, concat, out, saved_obs;
    PrecisionTensor grad_concat, grad_conv_proj, grad_vec_proj, grad_vec_in;
    PrecisionTensor conv_proj_wgrad, conv_proj_bgrad;
    PrecisionTensor embed_wgrad, vec_wgrad, vec_bgrad, trunk_wgrad, trunk_bgrad;
    FloatTensor embed_wgrad_f;
};

static NSMBWEncoderWeights* nsmbw_encoder_create(int obs_size, int hidden) {
    NSMBWEncoderWeights* ew = (NSMBWEncoderWeights*)calloc(1, sizeof(NSMBWEncoderWeights));
    ew->obs_size = obs_size;
    ew->hidden = hidden;
    conv_init(&ew->conv1, NM_TILE_CH, NM_C1_OC, 3, 1, NM_H, NM_W, true, 1);
    conv_init(&ew->conv2, NM_C1_OC,   NM_C2_OC, 3, 2, NM_C1_OH, NM_C1_OW, true, 1);
    conv_init(&ew->conv3, NM_C2_OC,   NM_C3_OC, 3, 2, NM_C2_OH, NM_C2_OW, true, 1);
    return ew;
}

static PrecisionTensor nsmbw_encoder_forward(void* w, void* activations, PrecisionTensor input, cudaStream_t stream) {
    NSMBWEncoderWeights* ew = (NSMBWEncoderWeights*)w;
    NSMBWEncoderActivations* a = (NSMBWEncoderActivations*)activations;
    int B = input.shape[0];

    if (a->saved_obs.data) puf_copy(&a->saved_obs, &input, stream);

    // 1. Tile 24x32 -> 8ch one-hot -> 3x chunked TensorCore Conv2D -> Linear(3072->192)+ReLU
    cudaMemsetAsync(a->tile_oh.data, 0,
        (int64_t)B * NM_TILE_CH * NM_TILE_N * sizeof(precision_t), stream);
    nsmbw_tile_onehot_kernel<<<grid_size(B * NM_TILE_N), BLOCK_SIZE, 0, stream>>>(
        a->tile_oh.data, input.data, B, ew->obs_size);
    nsmbw_gemm_conv_fwd(&ew->conv1, &a->conv1, a->tile_oh.data, a->col_buf.data, a->mm_buf.data, B, stream);
    nsmbw_gemm_conv_fwd(&ew->conv2, &a->conv2, a->conv1.out.data, a->col_buf.data, a->mm_buf.data, B, stream);
    nsmbw_gemm_conv_fwd(&ew->conv3, &a->conv3, a->conv2.out.data, a->col_buf.data, a->mm_buf.data, B, stream);

    PrecisionTensor conv3_2d = {.data = a->conv3.out.data, .shape = {B, NM_CONV_FLAT}};
    puf_mm(&conv3_2d, &ew->conv_proj_w, &a->conv_proj, stream);
    n3_bias_relu_kernel<<<grid_size(B * NM_CONV_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->conv_proj.data, ew->conv_proj_b.data, B * NM_CONV_PROJ, NM_CONV_PROJ);

    // 2. Mario + Semantic Actors + Profile Embeddings -> Linear(750->128)+ReLU
    nsmbw_vec_assemble_kernel<<<grid_size(B * NM_VEC_IN), BLOCK_SIZE, 0, stream>>>(
        a->vec_in.data, input.data, ew->embed_w.data, B, ew->obs_size);
    puf_mm(&a->vec_in, &ew->vec_w, &a->vec_proj, stream);
    n3_bias_relu_kernel<<<grid_size(B * NM_VEC_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->vec_proj.data, ew->vec_b.data, B * NM_VEC_PROJ, NM_VEC_PROJ);

    // 3. Concat(192+128=320) -> Trunk(320->hidden)+ReLU
    nsmbw_concat2_kernel<<<grid_size(B * NM_CONCAT), BLOCK_SIZE, 0, stream>>>(
        a->concat.data, a->conv_proj.data, a->vec_proj.data, B);
    puf_mm(&a->concat, &ew->trunk_w, &a->out, stream);
    n3_bias_relu_kernel<<<grid_size(B * ew->hidden), BLOCK_SIZE, 0, stream>>>(
        a->out.data, ew->trunk_b.data, B * ew->hidden, ew->hidden);
    return a->out;
}

static void nsmbw_encoder_backward(void* w, void* activations, PrecisionTensor grad, cudaStream_t stream) {
    NSMBWEncoderWeights* ew = (NSMBWEncoderWeights*)w;
    NSMBWEncoderActivations* a = (NSMBWEncoderActivations*)activations;
    int B = grad.shape[0], H = ew->hidden;

    // 1. Trunk backward
    n3_relu_backward_kernel<<<grid_size(B * H), BLOCK_SIZE, 0, stream>>>(
        grad.data, a->out.data, B * H);
    bias_grad_kernel<<<H, 256, 0, stream>>>(a->trunk_bgrad.data, grad.data, B, H);
    puf_mm_tn(&grad, &a->concat, &a->trunk_wgrad, stream);
    puf_mm_nn(&grad, &ew->trunk_w, &a->grad_concat, stream);

    nsmbw_split2_kernel<<<grid_size(B * NM_CONCAT), BLOCK_SIZE, 0, stream>>>(
        a->grad_conv_proj.data, a->grad_vec_proj.data, a->grad_concat.data, B);

    // 2. Vec + Profile Embedding backward
    n3_relu_backward_kernel<<<grid_size(B * NM_VEC_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->grad_vec_proj.data, a->vec_proj.data, B * NM_VEC_PROJ);
    bias_grad_kernel<<<NM_VEC_PROJ, 256, 0, stream>>>(
        a->vec_bgrad.data, a->grad_vec_proj.data, B, NM_VEC_PROJ);
    puf_mm_tn(&a->grad_vec_proj, &a->vec_in, &a->vec_wgrad, stream);
    puf_mm_nn(&a->grad_vec_proj, &ew->vec_w, &a->grad_vec_in, stream);

    cudaMemsetAsync(a->embed_wgrad_f.data, 0,
        NM_EMB_VOCAB * NM_EMB_DIM * sizeof(float), stream);
    nsmbw_embed_backward_kernel<<<grid_size(B * NM_K_ACT * NM_EMB_DIM), BLOCK_SIZE, 0, stream>>>(
        a->embed_wgrad_f.data, a->grad_vec_in.data, a->saved_obs.data, B, ew->obs_size);
    nsmbw_f32_to_prec_kernel<<<grid_size(NM_EMB_VOCAB * NM_EMB_DIM), BLOCK_SIZE, 0, stream>>>(
        a->embed_wgrad.data, a->embed_wgrad_f.data, NM_EMB_VOCAB * NM_EMB_DIM);

    // 3. Conv projection + 3-layer chunked TensorCore Conv2D backward
    n3_relu_backward_kernel<<<grid_size(B * NM_CONV_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->grad_conv_proj.data, a->conv_proj.data, B * NM_CONV_PROJ);
    bias_grad_kernel<<<NM_CONV_PROJ, 256, 0, stream>>>(
        a->conv_proj_bgrad.data, a->grad_conv_proj.data, B, NM_CONV_PROJ);
    PrecisionTensor conv3_2d = {.data = a->conv3.out.data, .shape = {B, NM_CONV_FLAT}};
    PrecisionTensor conv3_g2d = {.data = a->conv3.grad.data, .shape = {B, NM_CONV_FLAT}};
    puf_mm_tn(&a->grad_conv_proj, &conv3_2d, &a->conv_proj_wgrad, stream);
    puf_mm_nn(&a->grad_conv_proj, &ew->conv_proj_w, &conv3_g2d, stream);

    int n3 = B * NM_C3_OC * NM_C3_OH * NM_C3_OW;
    n3_relu_backward_kernel<<<grid_size(n3), BLOCK_SIZE, 0, stream>>>(a->conv3.grad.data, a->conv3.out.data, n3);
    n3_conv_bias_grad_nchw<<<NM_C3_OC, 256, 0, stream>>>(a->conv3.bgrad.data, a->conv3.grad.data, B, NM_C3_OC, NM_C3_OH * NM_C3_OW);
    nsmbw_gemm_conv_bwd(&ew->conv3, &a->conv3, a->conv2.grad.data, a->col_buf.data, a->mm_buf.data, B, stream);

    int n2 = B * NM_C2_OC * NM_C2_OH * NM_C2_OW;
    n3_relu_backward_kernel<<<grid_size(n2), BLOCK_SIZE, 0, stream>>>(a->conv2.grad.data, a->conv2.out.data, n2);
    n3_conv_bias_grad_nchw<<<NM_C2_OC, 256, 0, stream>>>(a->conv2.bgrad.data, a->conv2.grad.data, B, NM_C2_OC, NM_C2_OH * NM_C2_OW);
    nsmbw_gemm_conv_bwd(&ew->conv2, &a->conv2, a->conv1.grad.data, a->col_buf.data, a->mm_buf.data, B, stream);

    int n1 = B * NM_C1_OC * NM_C1_OH * NM_C1_OW;
    n3_relu_backward_kernel<<<grid_size(n1), BLOCK_SIZE, 0, stream>>>(a->conv1.grad.data, a->conv1.out.data, n1);
    n3_conv_bias_grad_nchw<<<NM_C1_OC, 256, 0, stream>>>(a->conv1.bgrad.data, a->conv1.grad.data, B, NM_C1_OC, NM_C1_OH * NM_C1_OW);
    nsmbw_gemm_conv_bwd(&ew->conv1, &a->conv1, nullptr, a->col_buf.data, a->mm_buf.data, B, stream);
}

static void nsmbw_conv_reg_train_gemm(ConvWeights* cw, ConvActivations* ca,
        Allocator* acts, Allocator* grads, int B) {
    ca->out         = {.shape = {B * cw->OC * cw->OH * cw->OW}};
    ca->grad        = {.shape = {B * cw->OC * cw->OH * cw->OW}};
    ca->saved_input = {.shape = {B * cw->IC * cw->IH * cw->IW}};
    ca->wgrad       = {.shape = {cw->OC, cw->IC * cw->K * cw->K}};
    ca->bgrad       = {.shape = {cw->OC}};
    alloc_register(acts, &ca->out);
    alloc_register(acts, &ca->grad);
    alloc_register(acts, &ca->saved_input);
    alloc_register(grads, &ca->wgrad);
    alloc_register(grads, &ca->bgrad);
}

static void nsmbw_encoder_init_weights(void* w, ulong* seed, cudaStream_t stream) {
    NSMBWEncoderWeights* ew = (NSMBWEncoderWeights*)w;
    conv_init_weights(&ew->conv1, seed, stream);
    conv_init_weights(&ew->conv2, seed, stream);
    conv_init_weights(&ew->conv3, seed, stream);
    puf_kaiming_init(&ew->conv_proj_w, std::sqrt(2.0f), (*seed)++, stream);
    cudaMemsetAsync(ew->conv_proj_b.data, 0, numel(ew->conv_proj_b.shape) * sizeof(precision_t), stream);
    puf_kaiming_init(&ew->embed_w, 0.25f, (*seed)++, stream);
    puf_kaiming_init(&ew->vec_w, std::sqrt(2.0f), (*seed)++, stream);
    cudaMemsetAsync(ew->vec_b.data, 0, numel(ew->vec_b.shape) * sizeof(precision_t), stream);
    puf_kaiming_init(&ew->trunk_w, std::sqrt(2.0f), (*seed)++, stream);
    cudaMemsetAsync(ew->trunk_b.data, 0, numel(ew->trunk_b.shape) * sizeof(precision_t), stream);
}

static void nsmbw_encoder_reg_params(void* w, Allocator* alloc) {
    NSMBWEncoderWeights* ew = (NSMBWEncoderWeights*)w;
    conv_reg_params(&ew->conv1, alloc);
    conv_reg_params(&ew->conv2, alloc);
    conv_reg_params(&ew->conv3, alloc);
    ew->conv_proj_w = {.shape = {NM_CONV_PROJ, NM_CONV_FLAT}};
    ew->conv_proj_b = {.shape = {NM_CONV_PROJ}};
    ew->embed_w     = {.shape = {NM_EMB_VOCAB, NM_EMB_DIM}};
    ew->vec_w       = {.shape = {NM_VEC_PROJ, NM_VEC_IN}};
    ew->vec_b       = {.shape = {NM_VEC_PROJ}};
    ew->trunk_w     = {.shape = {ew->hidden, NM_CONCAT}};
    ew->trunk_b     = {.shape = {ew->hidden}};
    alloc_register(alloc, &ew->conv_proj_w); alloc_register(alloc, &ew->conv_proj_b);
    alloc_register(alloc, &ew->embed_w);
    alloc_register(alloc, &ew->vec_w);       alloc_register(alloc, &ew->vec_b);
    alloc_register(alloc, &ew->trunk_w);     alloc_register(alloc, &ew->trunk_b);
}

static void nsmbw_encoder_reg_train(void* w, void* activations, Allocator* acts, Allocator* grads, int B_TT) {
    NSMBWEncoderWeights* ew = (NSMBWEncoderWeights*)w;
    NSMBWEncoderActivations* a = (NSMBWEncoderActivations*)activations;
    nsmbw_conv_reg_train_gemm(&ew->conv1, &a->conv1, acts, grads, B_TT);
    nsmbw_conv_reg_train_gemm(&ew->conv2, &a->conv2, acts, grads, B_TT);
    nsmbw_conv_reg_train_gemm(&ew->conv3, &a->conv3, acts, grads, B_TT);

    int chunk = (B_TT < NM_CONV_CHUNK) ? B_TT : NM_CONV_CHUNK;
    a->col_buf        = {.shape = {(int64_t)chunk * NM_COL_ELEMS_PER_B}};
    a->mm_buf         = {.shape = {(int64_t)chunk * NM_MM_ELEMS_PER_B}};
    a->tile_oh        = {.shape = {B_TT, NM_TILE_CH * NM_TILE_N}};
    a->conv_proj      = {.shape = {B_TT, NM_CONV_PROJ}};
    a->vec_in         = {.shape = {B_TT, NM_VEC_IN}};
    a->vec_proj       = {.shape = {B_TT, NM_VEC_PROJ}};
    a->concat         = {.shape = {B_TT, NM_CONCAT}};
    a->out            = {.shape = {B_TT, ew->hidden}};
    a->saved_obs      = {.shape = {B_TT, ew->obs_size}};
    a->grad_concat    = {.shape = {B_TT, NM_CONCAT}};
    a->grad_conv_proj = {.shape = {B_TT, NM_CONV_PROJ}};
    a->grad_vec_proj  = {.shape = {B_TT, NM_VEC_PROJ}};
    a->grad_vec_in    = {.shape = {B_TT, NM_VEC_IN}};
    a->embed_wgrad_f  = {.shape = {NM_EMB_VOCAB, NM_EMB_DIM}};
    alloc_register(acts, &a->col_buf);        alloc_register(acts, &a->mm_buf);
    alloc_register(acts, &a->tile_oh);        alloc_register(acts, &a->conv_proj);
    alloc_register(acts, &a->vec_in);         alloc_register(acts, &a->vec_proj);
    alloc_register(acts, &a->concat);         alloc_register(acts, &a->out);
    alloc_register(acts, &a->saved_obs);      alloc_register(acts, &a->grad_concat);
    alloc_register(acts, &a->grad_conv_proj); alloc_register(acts, &a->grad_vec_proj);
    alloc_register(acts, &a->grad_vec_in);    alloc_register(acts, &a->embed_wgrad_f);

    // IMPORTANT: register grads in the exact same order as reg_params!
    a->conv_proj_wgrad = {.shape = {NM_CONV_PROJ, NM_CONV_FLAT}};
    a->conv_proj_bgrad = {.shape = {NM_CONV_PROJ}};
    a->embed_wgrad     = {.shape = {NM_EMB_VOCAB, NM_EMB_DIM}};
    a->vec_wgrad       = {.shape = {NM_VEC_PROJ, NM_VEC_IN}};
    a->vec_bgrad       = {.shape = {NM_VEC_PROJ}};
    a->trunk_wgrad     = {.shape = {ew->hidden, NM_CONCAT}};
    a->trunk_bgrad     = {.shape = {ew->hidden}};
    alloc_register(grads, &a->conv_proj_wgrad); alloc_register(grads, &a->conv_proj_bgrad);
    alloc_register(grads, &a->embed_wgrad);
    alloc_register(grads, &a->vec_wgrad);       alloc_register(grads, &a->vec_bgrad);
    alloc_register(grads, &a->trunk_wgrad);     alloc_register(grads, &a->trunk_bgrad);
}

static void nsmbw_encoder_reg_rollout(void* w, void* activations, Allocator* alloc, int B) {
    NSMBWEncoderWeights* ew = (NSMBWEncoderWeights*)w;
    NSMBWEncoderActivations* a = (NSMBWEncoderActivations*)activations;
    a->conv1.out = {.shape = {B * NM_C1_OC * NM_C1_OH * NM_C1_OW}};
    a->conv2.out = {.shape = {B * NM_C2_OC * NM_C2_OH * NM_C2_OW}};
    a->conv3.out = {.shape = {B * NM_C3_OC * NM_C3_OH * NM_C3_OW}};
    int chunk = (B < NM_CONV_CHUNK) ? B : NM_CONV_CHUNK;
    a->col_buf   = {.shape = {(int64_t)chunk * NM_COL_ELEMS_PER_B}};
    a->mm_buf    = {.shape = {(int64_t)chunk * NM_MM_ELEMS_PER_B}};
    a->tile_oh   = {.shape = {B, NM_TILE_CH * NM_TILE_N}};
    a->conv_proj = {.shape = {B, NM_CONV_PROJ}};
    a->vec_in    = {.shape = {B, NM_VEC_IN}};
    a->vec_proj  = {.shape = {B, NM_VEC_PROJ}};
    a->concat    = {.shape = {B, NM_CONCAT}};
    a->out       = {.shape = {B, ew->hidden}};
    alloc_register(alloc, &a->conv1.out); alloc_register(alloc, &a->conv2.out);
    alloc_register(alloc, &a->conv3.out);
    alloc_register(alloc, &a->col_buf);   alloc_register(alloc, &a->mm_buf);
    alloc_register(alloc, &a->tile_oh);   alloc_register(alloc, &a->conv_proj);
    alloc_register(alloc, &a->vec_in);    alloc_register(alloc, &a->vec_proj);
    alloc_register(alloc, &a->concat);    alloc_register(alloc, &a->out);
}

static void* nsmbw_encoder_create_weights(void* self) {
    Encoder* e = (Encoder*)self;
    return nsmbw_encoder_create(e->in_dim, e->out_dim);
}
static void nsmbw_encoder_free_weights(void* weights) { free(weights); }
static void nsmbw_encoder_free_activations(void* activations) { free(activations); }

// ============================================================================
// Luminite Encoder: 15x21 tile grid -> 16 material channels -> 3-layer padded
// TensorCore Conv2D (chunked im2col + cuBLAS, shared with NSMBW) + scalar MLP
// over the actor scalar tail (84 floats for combat 399, 100 for progression
// 415; critic tail beyond actor_obs_size is never read) -> fused projection to
// hidden_size -> MinGRU.
// ============================================================================

static constexpr int LM_H = 15, LM_W = 21, LM_TILE_N = 315, LM_TILE_CH = 16;
static constexpr int LM_C1_OC = 32, LM_C1_OH = 15, LM_C1_OW = 21;
static constexpr int LM_C2_OC = 64, LM_C2_OH = 8,  LM_C2_OW = 11;
static constexpr int LM_C3_OC = 64, LM_C3_OH = 4,  LM_C3_OW = 6;
static constexpr int LM_CONV_FLAT = LM_C3_OC * LM_C3_OH * LM_C3_OW;  // 1536
static constexpr int LM_CONV_PROJ = 192;
static constexpr int LM_VEC_OFF   = 315;
static constexpr int LM_VEC_PROJ  = 128;
static constexpr int LM_CONCAT    = LM_CONV_PROJ + LM_VEC_PROJ;  // 320
// Per-sample scratch maxima across the three convs (im2col cols, GEMM rows x OC).
// With 16 input channels conv1's im2col (315 * 16 * 9 = 45,360) outgrows conv2's
// (88 * 32 * 9 = 25,344), so take the max explicitly.
static constexpr int LM_C1_COL_PER_B = LM_C1_OH * LM_C1_OW * LM_TILE_CH * 9;   // 45,360
static constexpr int LM_C2_COL_PER_B = LM_C2_OH * LM_C2_OW * LM_C1_OC * 9;     // 25,344
static constexpr int LM_C3_COL_PER_B = LM_C3_OH * LM_C3_OW * LM_C2_OC * 9;     // 13,824
static constexpr int LM_COL_ELEMS_PER_B =
    LM_C1_COL_PER_B > LM_C2_COL_PER_B
        ? (LM_C1_COL_PER_B > LM_C3_COL_PER_B ? LM_C1_COL_PER_B : LM_C3_COL_PER_B)
        : (LM_C2_COL_PER_B > LM_C3_COL_PER_B ? LM_C2_COL_PER_B : LM_C3_COL_PER_B);
static constexpr int LM_MM_ELEMS_PER_B  = LM_C1_OH * LM_C1_OW * LM_C1_OC;      // 10,080 (c1)
static_assert(LM_MM_ELEMS_PER_B >= LM_C2_OH * LM_C2_OW * LM_C2_OC, "mm scratch (c2)");
static_assert(LM_MM_ELEMS_PER_B >= LM_C3_OH * LM_C3_OW * LM_C3_OC, "mm scratch (c3)");

// Tile value -> one-hot material channel (16 channels, no aliasing between the
// combat codes {-0.5, 0, 0.1, 0.25, 0.5, 1.0} and the progression codes):
//   c0  air            |v| < 0.04
//   c1  foliage/torch  0.04 <= v < 0.12   (0.08, 0.10; combat nonsolid 0.1)
//   c2  dirt / soft    0.12 <= v < 0.20   (0.15)
//   c3  platform       0.20 <= v < 0.30   (0.25)
//   c4  stone          0.30 <= v < 0.40   (0.35)
//   c5  tree trunk     0.40 <= v < 0.50   (0.45)
//   c6  chest/crystal  0.50 <= v < 0.60   (0.55; combat 0.5)
//   c7  metal ore      0.60 <= v < 0.70   (0.65)
//   c8  work bench     0.70 <= v < 0.80   (0.75)
//   c9  furnace        0.80 <= v < 0.90   (0.85)
//   c10 anvil          0.90 <= v < 0.98   (0.95)
//   c11 other solid    v >= 0.98          (1.00)
//   c12 water / honey  -0.60 <= v < -0.10 (-0.40, -0.50)
//   c13 lava           v < -0.60          (-0.80)
//   c14..c15 reserved zero (16-channel TensorCore alignment)
// Every bin edge sits halfway between codes, so bf16 rounding never crosses one.
__device__ __forceinline__ int lum_tile_channel(float v) {
    if (fabsf(v) < 0.04f) return 0;
    if (v < 0.0f) {
        if (v < -0.60f) return 13;
        if (v < -0.10f) return 12;
        return -1;  // (-0.10, -0.04]: no code lives here
    }
    if (v < 0.12f) return 1;
    if (v < 0.20f) return 2;
    if (v < 0.30f) return 3;
    if (v < 0.40f) return 4;
    if (v < 0.50f) return 5;
    if (v < 0.60f) return 6;
    if (v < 0.70f) return 7;
    if (v < 0.80f) return 8;
    if (v < 0.90f) return 9;
    if (v < 0.98f) return 10;
    return 11;
}

// ============================================================================
// Luminite NHWC-fused Conv2D + Vectorized SMEM im2col/col2im helpers
// Keeps conv1 & conv2 activations in NHWC (eliminating rows_to_nchw,
// nchw_to_rows, mm_buf copies, and saved_input D2D memcpys) and fuses
// rows_to_nchw + bias + ReLU on tiny conv3 so conv_proj_w stays bit-identical
// with existing .bin checkpoints.
// ============================================================================

// One block per (b, oh): loads the 3 needed input rows into SMEM via uint4
// coalesced loads, then writes col_buf [b, oh, ow, ic, kh, kw] with zero
// integer divisions in the ow loop and 100% coalesced stores.
// Max SMEM: 3 * 21 * 64 * 2B = 8,064 bytes (<= 8 KB).
__global__ void im2col_3x3_nhwc_smem_kernel(
    const precision_t* __restrict__ input, precision_t* __restrict__ col,
    int B, int IC, int IH, int IW, int S, int OH, int OW) {
    __shared__ __align__(16) precision_t s_rows[3 * 21 * 64];
    int b  = blockIdx.x;
    int oh = blockIdx.y;
    if (b >= B || oh >= OH) return;

    int row_elems = IW * IC;
    int ih_base = oh * S - 1;
    const precision_t* in_b = input + (int64_t)b * IH * row_elems;
    precision_t zero = from_float(0.0f);

    // Phase 1: cooperatively load up to 3 input rows into SMEM
    for (int r = 0; r < 3; r++) {
        int ih = ih_base + r;
        precision_t* dst_r = s_rows + r * row_elems;
        if (ih >= 0 && ih < IH) {
            const precision_t* src_r = in_b + ih * row_elems;
            if ((row_elems & 7) == 0 && USE_BF16) {
                const uint4* s4 = (const uint4*)src_r;
                uint4* d4 = (uint4*)dst_r;
                int n4 = row_elems >> 3;
                for (int i = threadIdx.x; i < n4; i += blockDim.x) d4[i] = s4[i];
            } else {
                for (int i = threadIdx.x; i < row_elems; i += blockDim.x) dst_r[i] = src_r[i];
            }
        } else {
            for (int i = threadIdx.x; i < row_elems; i += blockDim.x) dst_r[i] = zero;
        }
    }
    __syncthreads();

    // Phase 2: precompute (ic, kh, kw) once per column slot, stream over ow
    int col_cols = IC * 9;
    precision_t* col_base = col + (int64_t)(b * OH + oh) * OW * col_cols;
    for (int c_idx = threadIdx.x; c_idx < col_cols; c_idx += blockDim.x) {
        int ic = c_idx / 9;
        int rem = c_idx - ic * 9;
        int kh = rem / 3;
        int kw = rem - kh * 3;
        const precision_t* s_kh = s_rows + kh * row_elems + ic;
        for (int ow = 0; ow < OW; ow++) {
            int iw = ow * S + kw - 1;
            precision_t v = (iw >= 0 && iw < IW) ? s_kh[iw * IC] : zero;
            col_base[ow * col_cols + c_idx] = v;
        }
    }
}

// One block per (b, ih): accumulates col2im directly into NHWC grad_input
// [b, ih, iw, ic] with zero atomics and coalesced writes.
__global__ void col2im_3x3_nhwc_kernel(
    const precision_t* __restrict__ col, precision_t* __restrict__ grad_input,
    int B, int IC, int IH, int IW, int S, int OH, int OW) {
    int b  = blockIdx.x;
    int ih = blockIdx.y;
    if (b >= B || ih >= IH) return;

    int row_elems = IW * IC;
    int col_cols = IC * 9;
    const precision_t* col_b = col + (int64_t)b * OH * OW * col_cols;
    precision_t* dst_r = grad_input + (int64_t)(b * IH + ih) * row_elems;

    for (int idx = threadIdx.x; idx < row_elems; idx += blockDim.x) {
        int iw = idx / IC;
        int ic = idx - iw * IC;
        float sum = 0.0f;
#pragma unroll
        for (int kh = 0; kh < 3; kh++) {
            int ih_off = ih + 1 - kh;
            if (ih_off < 0 || (S == 2 && (ih_off & 1))) continue;
            int oh = (S == 2) ? (ih_off >> 1) : ih_off;
            if (oh >= OH) continue;
#pragma unroll
            for (int kw = 0; kw < 3; kw++) {
                int iw_off = iw + 1 - kw;
                if (iw_off < 0 || (S == 2 && (iw_off & 1))) continue;
                int ow = (S == 2) ? (iw_off >> 1) : iw_off;
                if (ow >= OW) continue;
                int col_idx = (oh * OW + ow) * col_cols + ic * 9 + kh * 3 + kw;
                sum += to_float(col_b[col_idx]);
            }
        }
        dst_r[idx] = from_float(sum);
    }
}

__global__ void bias_relu_nhwc_kernel(
    precision_t* __restrict__ x, const precision_t* __restrict__ bias, int total, int OC) {
    if (USE_BF16 && (total & 1) == 0 && (OC & 1) == 0) {
        int idx2 = blockIdx.x * blockDim.x + threadIdx.x;
        int total2 = total >> 1;
        if (idx2 >= total2) return;
        int oc2 = idx2 & ((OC >> 1) - 1);
        const __nv_bfloat162* b2 = (const __nv_bfloat162*)bias;
        __nv_bfloat162* x2 = (__nv_bfloat162*)x;
        float2 xf = __bfloat1622float2(x2[idx2]);
        float2 bf = __bfloat1622float2(b2[oc2]);
        float2 of = {fmaxf(0.0f, xf.x + bf.x), fmaxf(0.0f, xf.y + bf.y)};
        x2[idx2] = __float22bfloat162_rn(of);
        return;
    }
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= total) return;
    int oc = idx & (OC - 1);  // OC is 32 or 64 (power of 2)
    float v = to_float(x[idx]) + to_float(bias[oc]);
    x[idx] = from_float(v > 0.0f ? v : 0.0f);
}

// Fused NHWC [B*OH*OW, OC] -> NCHW [B, OC, OH*OW] + bias + ReLU (used only for conv3)
__global__ void rows_to_nchw_bias_relu_kernel(
    const precision_t* __restrict__ src, precision_t* __restrict__ dst,
    const precision_t* __restrict__ bias, int B, int OC, int spatial) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * OC * spatial;
    if (idx >= total) return;
    int s = idx % spatial;
    int rem = idx / spatial;
    int oc = rem % OC;
    int b = rem / OC;
    float v = to_float(src[(b * spatial + s) * OC + oc]) + to_float(bias[oc]);
    dst[idx] = from_float(v > 0.0f ? v : 0.0f);
}

static void lum_gemm_conv_fwd(ConvWeights* cw, ConvActivations* ca,
        const precision_t* input_nhwc, precision_t* col_buf, precision_t* mm_buf,
        int B, bool out_nchw, cudaStream_t stream) {
    int IC = cw->IC, OC = cw->OC, S = cw->S;
    int IH = cw->IH, IW = cw->IW, OH = cw->OH, OW = cw->OW;
    int spatial = OH * OW;
    int col_cols = IC * 9;
    int in_stride = IH * IW * IC;
    int out_stride = spatial * OC;

    for (int b0 = 0; b0 < B; b0 += NM_CONV_CHUNK) {
        int bc = (B - b0 < NM_CONV_CHUNK) ? (B - b0) : NM_CONV_CHUNK;
        int col_rows = bc * spatial;
        int total_out = bc * out_stride;
        const precision_t* in_c = input_nhwc + (int64_t)b0 * in_stride;
        precision_t* out_c = ca->out.data + (int64_t)b0 * out_stride;

        dim3 im_grid(bc, OH);
        im2col_3x3_nhwc_smem_kernel<<<im_grid, BLOCK_SIZE, 0, stream>>>(
            in_c, col_buf, bc, IC, IH, IW, S, OH, OW);

        PrecisionTensor col_t = {.data = col_buf, .shape = {col_rows, col_cols}};
        if (!out_nchw) {
            // Write directly into NHWC ca->out (zero mm_buf copy, zero rows_to_nchw transpose)
            PrecisionTensor out_t = {.data = out_c, .shape = {col_rows, OC}};
            puf_mm(&col_t, &cw->w, &out_t, stream);
            int b_grid = (USE_BF16 && (total_out & 1) == 0) ? grid_size(total_out >> 1) : grid_size(total_out);
            bias_relu_nhwc_kernel<<<b_grid, BLOCK_SIZE, 0, stream>>>(
                out_c, cw->b.data, total_out, OC);
        } else {
            PrecisionTensor mm_t = {.data = mm_buf, .shape = {col_rows, OC}};
            puf_mm(&col_t, &cw->w, &mm_t, stream);
            rows_to_nchw_bias_relu_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
                mm_buf, out_c, cw->b.data, bc, OC, spatial);
        }
    }
}

static void lum_gemm_conv_bwd(ConvWeights* cw, ConvActivations* ca,
        const precision_t* saved_input_nhwc, precision_t* input_grad_nhwc,
        precision_t* col_buf, precision_t* mm_buf,
        int B, bool grad_is_nchw, cudaStream_t stream) {
    int IC = cw->IC, OC = cw->OC, S = cw->S;
    int IH = cw->IH, IW = cw->IW, OH = cw->OH, OW = cw->OW;
    int spatial = OH * OW;
    int col_cols = IC * 9;
    int in_stride = IH * IW * IC;
    int out_stride = spatial * OC;

    for (int b0 = 0; b0 < B; b0 += NM_CONV_CHUNK) {
        int bc = (B - b0 < NM_CONV_CHUNK) ? (B - b0) : NM_CONV_CHUNK;
        int col_rows = bc * spatial;
        int total_out = bc * out_stride;
        const precision_t* in_c = saved_input_nhwc + (int64_t)b0 * in_stride;
        precision_t* go_c = ca->grad.data + (int64_t)b0 * out_stride;
        precision_t* go_rows = go_c;
        if (grad_is_nchw) {
            nchw_to_rows_kernel<<<grid_size(total_out), BLOCK_SIZE, 0, stream>>>(
                go_c, mm_buf, bc, OC, spatial);
            go_rows = mm_buf;
        }
        dim3 im_grid(bc, OH);
        im2col_3x3_nhwc_smem_kernel<<<im_grid, BLOCK_SIZE, 0, stream>>>(
            in_c, col_buf, bc, IC, IH, IW, S, OH, OW);

        float beta = (b0 == 0) ? 0.0f : 1.0f;
        cublasGemmExDense(CUBLAS_OP_T, CUBLAS_OP_N, OC, col_cols, col_rows,
            go_rows, col_buf, ca->wgrad.data, stream, 1.0f, beta);

        if (input_grad_nhwc) {
            PrecisionTensor go_t  = {.data = go_rows, .shape = {col_rows, OC}};
            PrecisionTensor col_t = {.data = col_buf, .shape = {col_rows, col_cols}};
            puf_mm_nn(&go_t, &cw->w, &col_t, stream);
            dim3 ci_grid(bc, IH);
            col2im_3x3_nhwc_kernel<<<ci_grid, BLOCK_SIZE, 0, stream>>>(
                col_buf, input_grad_nhwc + (int64_t)b0 * in_stride,
                bc, IC, IH, IW, S, OH, OW);
        }
    }
}

static void lum_conv_reg_train_gemm(ConvWeights* cw, ConvActivations* ca,
        Allocator* acts, Allocator* grads, int B) {
    ca->out   = {.shape = {B * cw->OC * cw->OH * cw->OW}};
    ca->grad  = {.shape = {B * cw->OC * cw->OH * cw->OW}};
    ca->wgrad = {.shape = {cw->OC, cw->IC * cw->K * cw->K}};
    ca->bgrad = {.shape = {cw->OC}};
    alloc_register(acts, &ca->out);
    alloc_register(acts, &ca->grad);
    alloc_register(grads, &ca->wgrad);
    alloc_register(grads, &ca->bgrad);
}

// NHWC output [B, 15, 21, 16]: 16 threads per pixel (100% coalesced 128B stores,
// 1 warp covers 2 pixels; broadcasts tile value via __shfl_sync).
__global__ void lum_tile_channels_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ obs, int B, int obs_size) {
    int64_t idx = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    int64_t total = (int64_t)B * LM_TILE_N * LM_TILE_CH;
    if (idx >= total) return;
    int c = (int)(idx & (LM_TILE_CH - 1));
    int64_t pix = idx >> 4;  // LM_TILE_CH == 16
    int b = (int)(pix / LM_TILE_N);
    int i = (int)(pix - (int64_t)b * LM_TILE_N);
    int ch = 0;
    if (c == 0) {
        ch = lum_tile_channel(to_float(obs[(int64_t)b * obs_size + i]));
    }
    unsigned mask = __activemask();
    int src_lane = (threadIdx.x & 31) & ~15;  // 0 for first half-warp, 16 for second
    ch = __shfl_sync(mask, ch, src_lane);
    out[idx] = from_float(c == ch ? 1.0f : 0.0f);
}

__global__ void lum_vec_gather_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ obs,
    int B, int obs_stride, int vec_in) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * vec_in) return;
    int b = idx / vec_in;
    int c = idx % vec_in;
    out[idx] = obs[(int64_t)b * obs_stride + LM_VEC_OFF + c];
}

__global__ void lum_concat2_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ a,
    const precision_t* __restrict__ b_in, int B) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * LM_CONCAT) return;
    int row = idx / LM_CONCAT;
    int col = idx % LM_CONCAT;
    out[idx] = (col < LM_CONV_PROJ)
        ? a[row * LM_CONV_PROJ + col]
        : b_in[row * LM_VEC_PROJ + (col - LM_CONV_PROJ)];
}

__global__ void lum_split2_kernel(
    precision_t* __restrict__ grad_a, precision_t* __restrict__ grad_b,
    const precision_t* __restrict__ grad_concat, int B) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= B * LM_CONCAT) return;
    int row = idx / LM_CONCAT;
    int col = idx % LM_CONCAT;
    if (col < LM_CONV_PROJ) {
        grad_a[row * LM_CONV_PROJ + col] = grad_concat[idx];
    } else {
        grad_b[row * LM_VEC_PROJ + (col - LM_CONV_PROJ)] = grad_concat[idx];
    }
}

struct LumEncoderWeights {
    ConvWeights conv1, conv2, conv3;
    PrecisionTensor conv_proj_w, conv_proj_b;
    PrecisionTensor vec_w, vec_b;
    PrecisionTensor trunk_w, trunk_b;
    int obs_size, vec_in, hidden;
};

struct LumEncoderActivations {
    ConvActivations conv1, conv2, conv3;
    PrecisionTensor col_buf, mm_buf;  // shared chunked im2col / GEMM scratch
    PrecisionTensor tile_ch, conv_proj, vec_in, vec_proj, concat, out;
    PrecisionTensor grad_concat, grad_conv_proj, grad_vec_proj;
    PrecisionTensor conv_proj_wgrad, conv_proj_bgrad;
    PrecisionTensor vec_wgrad, vec_bgrad, trunk_wgrad, trunk_bgrad;
};

static LumEncoderWeights* lum_encoder_create(int actor_obs_size, int obs_stride, int hidden) {
    LumEncoderWeights* ew = (LumEncoderWeights*)calloc(1, sizeof(LumEncoderWeights));
    ew->obs_size = obs_stride;
    ew->vec_in = actor_obs_size - LM_VEC_OFF;
    ew->hidden = hidden;
    conv_init(&ew->conv1, LM_TILE_CH, LM_C1_OC, 3, 1, LM_H, LM_W, true, 1);
    conv_init(&ew->conv2, LM_C1_OC,   LM_C2_OC, 3, 2, LM_C1_OH, LM_C1_OW, true, 1);
    conv_init(&ew->conv3, LM_C2_OC,   LM_C3_OC, 3, 2, LM_C2_OH, LM_C2_OW, true, 1);
    return ew;
}

static PrecisionTensor lum_encoder_forward(void* w, void* activations, PrecisionTensor input, cudaStream_t stream) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    LumEncoderActivations* a = (LumEncoderActivations*)activations;
    int B = input.shape[0];

    // 1. 15x21 grid -> 16 NHWC channels -> 3 fused SMEM convs -> Linear(1536->192)+ReLU
    lum_tile_channels_kernel<<<grid_size(B * LM_TILE_N * LM_TILE_CH), BLOCK_SIZE, 0, stream>>>(
        a->tile_ch.data, input.data, B, ew->obs_size);
    lum_gemm_conv_fwd(&ew->conv1, &a->conv1, a->tile_ch.data, a->col_buf.data, a->mm_buf.data, B, false, stream);
    lum_gemm_conv_fwd(&ew->conv2, &a->conv2, a->conv1.out.data, a->col_buf.data, a->mm_buf.data, B, false, stream);
    lum_gemm_conv_fwd(&ew->conv3, &a->conv3, a->conv2.out.data, a->col_buf.data, a->mm_buf.data, B, true, stream);
    PrecisionTensor conv3_2d = {.data = a->conv3.out.data, .shape = {B, LM_CONV_FLAT}};
    puf_mm(&conv3_2d, &ew->conv_proj_w, &a->conv_proj, stream);
    n3_bias_relu_kernel<<<grid_size(B * LM_CONV_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->conv_proj.data, ew->conv_proj_b.data, B * LM_CONV_PROJ, LM_CONV_PROJ);

    // 2. Scalars -> Linear(vec_in->128)+ReLU
    lum_vec_gather_kernel<<<grid_size(B * ew->vec_in), BLOCK_SIZE, 0, stream>>>(
        a->vec_in.data, input.data, B, ew->obs_size, ew->vec_in);
    puf_mm(&a->vec_in, &ew->vec_w, &a->vec_proj, stream);
    n3_bias_relu_kernel<<<grid_size(B * LM_VEC_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->vec_proj.data, ew->vec_b.data, B * LM_VEC_PROJ, LM_VEC_PROJ);

    // 3. Concat(320) -> Linear(320->hidden)+ReLU
    lum_concat2_kernel<<<grid_size(B * LM_CONCAT), BLOCK_SIZE, 0, stream>>>(
        a->concat.data, a->conv_proj.data, a->vec_proj.data, B);
    puf_mm(&a->concat, &ew->trunk_w, &a->out, stream);
    n3_bias_relu_kernel<<<grid_size(B * ew->hidden), BLOCK_SIZE, 0, stream>>>(
        a->out.data, ew->trunk_b.data, B * ew->hidden, ew->hidden);
    return a->out;
}

static void lum_encoder_backward(void* w, void* activations, PrecisionTensor grad, cudaStream_t stream) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    LumEncoderActivations* a = (LumEncoderActivations*)activations;
    int B = grad.shape[0], H = ew->hidden;

    n3_relu_backward_kernel<<<grid_size(B * H), BLOCK_SIZE, 0, stream>>>(grad.data, a->out.data, B * H);
    bias_grad_kernel<<<H, 256, 0, stream>>>(a->trunk_bgrad.data, grad.data, B, H);
    puf_mm_tn(&grad, &a->concat, &a->trunk_wgrad, stream);
    puf_mm_nn(&grad, &ew->trunk_w, &a->grad_concat, stream);
    lum_split2_kernel<<<grid_size(B * LM_CONCAT), BLOCK_SIZE, 0, stream>>>(
        a->grad_conv_proj.data, a->grad_vec_proj.data, a->grad_concat.data, B);

    // Scalar MLP (input is raw obs, no further backward needed)
    n3_relu_backward_kernel<<<grid_size(B * LM_VEC_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->grad_vec_proj.data, a->vec_proj.data, B * LM_VEC_PROJ);
    bias_grad_kernel<<<LM_VEC_PROJ, 256, 0, stream>>>(a->vec_bgrad.data, a->grad_vec_proj.data, B, LM_VEC_PROJ);
    puf_mm_tn(&a->grad_vec_proj, &a->vec_in, &a->vec_wgrad, stream);

    // Conv projection + 3 chunked conv layers
    n3_relu_backward_kernel<<<grid_size(B * LM_CONV_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->grad_conv_proj.data, a->conv_proj.data, B * LM_CONV_PROJ);
    bias_grad_kernel<<<LM_CONV_PROJ, 256, 0, stream>>>(
        a->conv_proj_bgrad.data, a->grad_conv_proj.data, B, LM_CONV_PROJ);
    PrecisionTensor conv3_2d = {.data = a->conv3.out.data, .shape = {B, LM_CONV_FLAT}};
    PrecisionTensor conv3_g2d = {.data = a->conv3.grad.data, .shape = {B, LM_CONV_FLAT}};
    puf_mm_tn(&a->grad_conv_proj, &conv3_2d, &a->conv_proj_wgrad, stream);
    puf_mm_nn(&a->grad_conv_proj, &ew->conv_proj_w, &conv3_g2d, stream);

    int n3 = B * LM_C3_OC * LM_C3_OH * LM_C3_OW;
    n3_relu_backward_kernel<<<grid_size(n3), BLOCK_SIZE, 0, stream>>>(a->conv3.grad.data, a->conv3.out.data, n3);
    n3_conv_bias_grad_nchw<<<LM_C3_OC, 256, 0, stream>>>(a->conv3.bgrad.data, a->conv3.grad.data, B, LM_C3_OC, LM_C3_OH * LM_C3_OW);
    lum_gemm_conv_bwd(&ew->conv3, &a->conv3, a->conv2.out.data, a->conv2.grad.data, a->col_buf.data, a->mm_buf.data, B, true, stream);

    int n2 = B * LM_C2_OC * LM_C2_OH * LM_C2_OW;
    n3_relu_backward_kernel<<<grid_size(n2), BLOCK_SIZE, 0, stream>>>(a->conv2.grad.data, a->conv2.out.data, n2);
    bias_grad_kernel<<<LM_C2_OC, 256, 0, stream>>>(a->conv2.bgrad.data, a->conv2.grad.data, B * LM_C2_OH * LM_C2_OW, LM_C2_OC);
    lum_gemm_conv_bwd(&ew->conv2, &a->conv2, a->conv1.out.data, a->conv1.grad.data, a->col_buf.data, a->mm_buf.data, B, false, stream);

    int n1 = B * LM_C1_OC * LM_C1_OH * LM_C1_OW;
    n3_relu_backward_kernel<<<grid_size(n1), BLOCK_SIZE, 0, stream>>>(a->conv1.grad.data, a->conv1.out.data, n1);
    bias_grad_kernel<<<LM_C1_OC, 256, 0, stream>>>(a->conv1.bgrad.data, a->conv1.grad.data, B * LM_C1_OH * LM_C1_OW, LM_C1_OC);
    lum_gemm_conv_bwd(&ew->conv1, &a->conv1, a->tile_ch.data, nullptr, a->col_buf.data, a->mm_buf.data, B, false, stream);
}

static void lum_encoder_init_weights(void* w, ulong* seed, cudaStream_t stream) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    conv_init_weights(&ew->conv1, seed, stream);
    conv_init_weights(&ew->conv2, seed, stream);
    conv_init_weights(&ew->conv3, seed, stream);
    puf_kaiming_init(&ew->conv_proj_w, std::sqrt(2.0f), (*seed)++, stream);
    cudaMemsetAsync(ew->conv_proj_b.data, 0, numel(ew->conv_proj_b.shape) * sizeof(precision_t), stream);
    puf_kaiming_init(&ew->vec_w, std::sqrt(2.0f), (*seed)++, stream);
    cudaMemsetAsync(ew->vec_b.data, 0, numel(ew->vec_b.shape) * sizeof(precision_t), stream);
    puf_kaiming_init(&ew->trunk_w, std::sqrt(2.0f), (*seed)++, stream);
    cudaMemsetAsync(ew->trunk_b.data, 0, numel(ew->trunk_b.shape) * sizeof(precision_t), stream);
}

static void lum_encoder_reg_params(void* w, Allocator* alloc) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    conv_reg_params(&ew->conv1, alloc);
    conv_reg_params(&ew->conv2, alloc);
    conv_reg_params(&ew->conv3, alloc);
    ew->conv_proj_w = {.shape = {LM_CONV_PROJ, LM_CONV_FLAT}};
    ew->conv_proj_b = {.shape = {LM_CONV_PROJ}};
    ew->vec_w       = {.shape = {LM_VEC_PROJ, ew->vec_in}};
    ew->vec_b       = {.shape = {LM_VEC_PROJ}};
    ew->trunk_w     = {.shape = {ew->hidden, LM_CONCAT}};
    ew->trunk_b     = {.shape = {ew->hidden}};
    alloc_register(alloc, &ew->conv_proj_w); alloc_register(alloc, &ew->conv_proj_b);
    alloc_register(alloc, &ew->vec_w);       alloc_register(alloc, &ew->vec_b);
    alloc_register(alloc, &ew->trunk_w);     alloc_register(alloc, &ew->trunk_b);
}

static void lum_encoder_reg_train(void* w, void* activations, Allocator* acts, Allocator* grads, int B_TT) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    LumEncoderActivations* a = (LumEncoderActivations*)activations;
    // conv grads registered first, in reg_params order (no saved_input copies needed)
    lum_conv_reg_train_gemm(&ew->conv1, &a->conv1, acts, grads, B_TT);
    lum_conv_reg_train_gemm(&ew->conv2, &a->conv2, acts, grads, B_TT);
    lum_conv_reg_train_gemm(&ew->conv3, &a->conv3, acts, grads, B_TT);

    int chunk = (B_TT < NM_CONV_CHUNK) ? B_TT : NM_CONV_CHUNK;
    a->col_buf        = {.shape = {(int64_t)chunk * LM_COL_ELEMS_PER_B}};
    a->mm_buf         = {.shape = {(int64_t)chunk * LM_MM_ELEMS_PER_B}};
    a->tile_ch        = {.shape = {B_TT, LM_TILE_CH * LM_TILE_N}};
    a->conv_proj      = {.shape = {B_TT, LM_CONV_PROJ}};
    a->vec_in         = {.shape = {B_TT, ew->vec_in}};
    a->vec_proj       = {.shape = {B_TT, LM_VEC_PROJ}};
    a->concat         = {.shape = {B_TT, LM_CONCAT}};
    a->out            = {.shape = {B_TT, ew->hidden}};
    a->grad_concat    = {.shape = {B_TT, LM_CONCAT}};
    a->grad_conv_proj = {.shape = {B_TT, LM_CONV_PROJ}};
    a->grad_vec_proj  = {.shape = {B_TT, LM_VEC_PROJ}};
    alloc_register(acts, &a->col_buf);        alloc_register(acts, &a->mm_buf);
    alloc_register(acts, &a->tile_ch);        alloc_register(acts, &a->conv_proj);
    alloc_register(acts, &a->vec_in);         alloc_register(acts, &a->vec_proj);
    alloc_register(acts, &a->concat);         alloc_register(acts, &a->out);
    alloc_register(acts, &a->grad_concat);    alloc_register(acts, &a->grad_conv_proj);
    alloc_register(acts, &a->grad_vec_proj);

    a->conv_proj_wgrad = {.shape = {LM_CONV_PROJ, LM_CONV_FLAT}};
    a->conv_proj_bgrad = {.shape = {LM_CONV_PROJ}};
    a->vec_wgrad       = {.shape = {LM_VEC_PROJ, ew->vec_in}};
    a->vec_bgrad       = {.shape = {LM_VEC_PROJ}};
    a->trunk_wgrad     = {.shape = {ew->hidden, LM_CONCAT}};
    a->trunk_bgrad     = {.shape = {ew->hidden}};
    alloc_register(grads, &a->conv_proj_wgrad); alloc_register(grads, &a->conv_proj_bgrad);
    alloc_register(grads, &a->vec_wgrad);       alloc_register(grads, &a->vec_bgrad);
    alloc_register(grads, &a->trunk_wgrad);     alloc_register(grads, &a->trunk_bgrad);
}

static void lum_encoder_reg_rollout(void* w, void* activations, Allocator* alloc, int B) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    LumEncoderActivations* a = (LumEncoderActivations*)activations;
    a->conv1.out = {.shape = {B * LM_C1_OC * LM_C1_OH * LM_C1_OW}};
    a->conv2.out = {.shape = {B * LM_C2_OC * LM_C2_OH * LM_C2_OW}};
    a->conv3.out = {.shape = {B * LM_C3_OC * LM_C3_OH * LM_C3_OW}};
    int chunk = (B < NM_CONV_CHUNK) ? B : NM_CONV_CHUNK;
    a->col_buf   = {.shape = {(int64_t)chunk * LM_COL_ELEMS_PER_B}};
    a->mm_buf    = {.shape = {(int64_t)chunk * LM_MM_ELEMS_PER_B}};
    a->tile_ch   = {.shape = {B, LM_TILE_CH * LM_TILE_N}};
    a->conv_proj = {.shape = {B, LM_CONV_PROJ}};
    a->vec_in    = {.shape = {B, ew->vec_in}};
    a->vec_proj  = {.shape = {B, LM_VEC_PROJ}};
    a->concat    = {.shape = {B, LM_CONCAT}};
    a->out       = {.shape = {B, ew->hidden}};
    alloc_register(alloc, &a->conv1.out); alloc_register(alloc, &a->conv2.out);
    alloc_register(alloc, &a->conv3.out);
    alloc_register(alloc, &a->col_buf);   alloc_register(alloc, &a->mm_buf);
    alloc_register(alloc, &a->tile_ch);   alloc_register(alloc, &a->conv_proj);
    alloc_register(alloc, &a->vec_in);    alloc_register(alloc, &a->vec_proj);
    alloc_register(alloc, &a->concat);    alloc_register(alloc, &a->out);
}

static void* lum_encoder_create_weights(void* self) {
    Encoder* e = (Encoder*)self;
    return lum_encoder_create(e->in_dim, e->obs_stride > 0 ? e->obs_stride : e->in_dim, e->out_dim);
}
static void lum_encoder_free_weights(void* weights) { free(weights); }
static void lum_encoder_free_activations(void* activations) { free(activations); }

// Override encoder vtable for Luminite.
static void create_custom_encoder(const std::string& env_name, Encoder* enc) {
    if (env_name == "luminite") {
        *enc = Encoder{
            .forward = lum_encoder_forward,
            .backward = lum_encoder_backward,
            .init_weights = lum_encoder_init_weights,
            .reg_params = lum_encoder_reg_params,
            .reg_train = lum_encoder_reg_train,
            .reg_rollout = lum_encoder_reg_rollout,
            .create_weights = lum_encoder_create_weights,
            .free_weights = lum_encoder_free_weights,
            .free_activations = lum_encoder_free_activations,
            .in_dim = enc->in_dim, .out_dim = enc->out_dim,
            .obs_stride = enc->obs_stride,
            .activation_size = sizeof(LumEncoderActivations),
        };
    }
}
