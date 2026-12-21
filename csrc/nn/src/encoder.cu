// encoder.cu - Luminite CUDA observation encoder (zero cuDNN, zero external env baggage).
// 15x21 tile grid -> 16 material channels (NHWC) -> 3-layer SMEM im2col + cuBLAS Conv2D
// + scalar MLP over actor scalar tail -> fused 320 -> hidden_size projection for MinGRU.
// Included by ppo.cu after models.cu (uses precision_t, PrecisionTensor, Allocator, nn_mm).

#ifndef LUMINITE_NN_ENCODER_CU
#define LUMINITE_NN_ENCODER_CU

// ---- Minimal Conv2D structs (cuBLAS GEMM path, no cuDNN) ----

struct ConvWeights {
    PrecisionTensor w, b;  // w: (OC, IC*K*K), b: (OC)
    int IC, OC, K, S, P, IH, IW, OH, OW;
    bool relu;
};

struct ConvActivations {
    PrecisionTensor out, grad;
    PrecisionTensor wgrad, bgrad;
};

static void conv_init(ConvWeights* cw, int IC, int OC, int K, int S, int IH, int IW, bool relu, int P = 0) {
    cw->IC = IC; cw->OC = OC; cw->K = K; cw->S = S; cw->P = P; cw->IH = IH; cw->IW = IW;
    cw->OH = (IH + 2 * P - K) / S + 1;
    cw->OW = (IW + 2 * P - K) / S + 1;
    cw->relu = relu;
}

static void conv_reg_params(ConvWeights* cw, Allocator* alloc) {
    cw->w = {.shape = {cw->OC, cw->IC * cw->K * cw->K}};
    cw->b = {.shape = {cw->OC}};
    alloc_register(alloc, &cw->w);
    alloc_register(alloc, &cw->b);
}

static void conv_init_weights(ConvWeights* cw, uint64_t* seed, cudaStream_t stream) {
    PrecisionTensor wt = {.data = cw->w.data, .shape = {cw->OC, cw->IC * cw->K * cw->K}};
    nn_kaiming_init(&wt, 1.0f, (*seed)++, stream);
    cudaMemsetAsync(cw->b.data, 0, numel(cw->b.shape) * sizeof(precision_t), stream);
}

// ---- Elementwise, bias, and transpose kernels ----

__global__ void enc_bias_relu_kernel(
    precision_t* __restrict__ data, const precision_t* __restrict__ bias, int total, int dim) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= total) return;
    data[idx] = from_float(fmaxf(0.0f, to_float(data[idx]) + to_float(bias[idx % dim])));
}

__global__ void enc_relu_backward_kernel(
    precision_t* __restrict__ grad, const precision_t* __restrict__ out, int total) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= total) return;
    if (to_float(out[idx]) <= 0.0f) grad[idx] = from_float(0.0f);
}

__global__ void enc_bias_grad_kernel(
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

__global__ void enc_conv_bias_grad_nchw(
    precision_t* __restrict__ bgrad, const precision_t* __restrict__ grad,
    int B, int OC, int spatial) {
    int oc = blockIdx.x;
    if (oc >= OC) return;
    float sum = 0.0f;
    int total = B * spatial;
    for (int i = threadIdx.x; i < total; i += blockDim.x) {
        int b = i / spatial, s = i % spatial;
        sum += to_float(grad[(int64_t)b * OC * spatial + oc * spatial + s]);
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

// Transpose (B, OC, OH, OW) -> (B*OH*OW, OC) for conv3 backward
__global__ void nchw_to_rows_kernel(
    const precision_t* __restrict__ src, precision_t* __restrict__ dst,
    int B, int OC, int spatial) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int total = B * OC * spatial;
    if (idx >= total) return;
    int b = idx / (OC * spatial);
    int oc = (idx / spatial) % OC;
    int s = idx % spatial;
    dst[(b * spatial + s) * OC + oc] = src[idx];
}

// ============================================================================
// Luminite Encoder Constants
// ============================================================================

static constexpr int LM_CONV_CHUNK = 1024;
static constexpr int LM_H = 15, LM_W = 21, LM_TILE_N = 315, LM_TILE_CH = 16;
static constexpr int LM_C1_OC = 32, LM_C1_OH = 15, LM_C1_OW = 21;
static constexpr int LM_C2_OC = 64, LM_C2_OH = 8,  LM_C2_OW = 11;
static constexpr int LM_C3_OC = 64, LM_C3_OH = 4,  LM_C3_OW = 6;
static constexpr int LM_CONV_FLAT = LM_C3_OC * LM_C3_OH * LM_C3_OW;  // 1536
static constexpr int LM_CONV_PROJ = 192;
static constexpr int LM_VEC_OFF   = 315;
static constexpr int LM_VEC_PROJ  = 128;
static constexpr int LM_CONCAT    = LM_CONV_PROJ + LM_VEC_PROJ;  // 320

static constexpr int LM_C1_COL_PER_B = LM_C1_OH * LM_C1_OW * LM_TILE_CH * 9;  // 45,360
static constexpr int LM_C2_COL_PER_B = LM_C2_OH * LM_C2_OW * LM_C1_OC * 9;    // 25,344
static constexpr int LM_C3_COL_PER_B = LM_C3_OH * LM_C3_OW * LM_C2_OC * 9;    // 13,824
static constexpr int LM_COL_ELEMS_PER_B =
    LM_C1_COL_PER_B > LM_C2_COL_PER_B
        ? (LM_C1_COL_PER_B > LM_C3_COL_PER_B ? LM_C1_COL_PER_B : LM_C3_COL_PER_B)
        : (LM_C2_COL_PER_B > LM_C3_COL_PER_B ? LM_C2_COL_PER_B : LM_C3_COL_PER_B);
static constexpr int LM_MM_ELEMS_PER_B = LM_C1_OH * LM_C1_OW * LM_C1_OC;      // 10,080
static_assert(LM_MM_ELEMS_PER_B >= LM_C2_OH * LM_C2_OW * LM_C2_OC, "mm scratch (c2)");
static_assert(LM_MM_ELEMS_PER_B >= LM_C3_OH * LM_C3_OW * LM_C3_OC, "mm scratch (c3)");

// Tile value -> one-hot material channel (16 channels, TensorCore-aligned)
__device__ __forceinline__ int lum_tile_channel(float v) {
    if (fabsf(v) < 0.04f) return 0;
    if (v < 0.0f) {
        if (v < -0.60f) return 13;
        if (v < -0.10f) return 12;
        return -1;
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
// NHWC-fused Conv2D + Vectorized SMEM im2col/col2im
// Keeps conv1 & conv2 activations in NHWC (eliminating rows_to_nchw,
// nchw_to_rows, mm_buf copies, and saved_input D2D memcpys) and fuses
// rows_to_nchw + bias + ReLU on tiny conv3 so conv_proj_w stays bit-identical
// with existing .bin checkpoints.
// ============================================================================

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
    int oc = idx & (OC - 1);
    float v = to_float(x[idx]) + to_float(bias[oc]);
    x[idx] = from_float(v > 0.0f ? v : 0.0f);
}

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

    for (int b0 = 0; b0 < B; b0 += LM_CONV_CHUNK) {
        int bc = (B - b0 < LM_CONV_CHUNK) ? (B - b0) : LM_CONV_CHUNK;
        int col_rows = bc * spatial;
        int total_out = bc * out_stride;
        const precision_t* in_c = input_nhwc + (int64_t)b0 * in_stride;
        precision_t* out_c = ca->out.data + (int64_t)b0 * out_stride;

        dim3 im_grid(bc, OH);
        im2col_3x3_nhwc_smem_kernel<<<im_grid, BLOCK_SIZE, 0, stream>>>(
            in_c, col_buf, bc, IC, IH, IW, S, OH, OW);

        PrecisionTensor col_t = {.data = col_buf, .shape = {col_rows, col_cols}};
        if (!out_nchw) {
            PrecisionTensor out_t = {.data = out_c, .shape = {col_rows, OC}};
            nn_mm(&col_t, &cw->w, &out_t, stream);
            int b_grid = (USE_BF16 && (total_out & 1) == 0) ? grid_size(total_out >> 1) : grid_size(total_out);
            bias_relu_nhwc_kernel<<<b_grid, BLOCK_SIZE, 0, stream>>>(
                out_c, cw->b.data, total_out, OC);
        } else {
            PrecisionTensor mm_t = {.data = mm_buf, .shape = {col_rows, OC}};
            nn_mm(&col_t, &cw->w, &mm_t, stream);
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

    for (int b0 = 0; b0 < B; b0 += LM_CONV_CHUNK) {
        int bc = (B - b0 < LM_CONV_CHUNK) ? (B - b0) : LM_CONV_CHUNK;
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
            nn_mm_nn(&go_t, &cw->w, &col_t, stream);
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

// NHWC output [B, 15, 21, 16]: 16 threads per pixel (coalesced 128B stores via __shfl_sync)
__global__ void lum_tile_channels_kernel(
    precision_t* __restrict__ out, const precision_t* __restrict__ obs, int B, int obs_size,
    int puffer_obs) {
    int64_t idx = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    int64_t total = (int64_t)B * LM_TILE_N * LM_TILE_CH;
    if (idx >= total) return;
    int c = (int)(idx & (LM_TILE_CH - 1));
    int64_t pix = idx >> 4;
    int b = (int)(pix / LM_TILE_N);
    int i = (int)(pix - (int64_t)b * LM_TILE_N);
    int ch = 0;
    if (c == 0) {
        float v = to_float(obs[(int64_t)b * obs_size + i]);
        if (puffer_obs) {
            ch = __float2int_rn(v);
            if (ch < 0 || ch >= LM_TILE_CH) ch = 0;
        } else {
            ch = lum_tile_channel(v);
        }
    }
    unsigned mask = __activemask();
    int src_lane = (threadIdx.x & 31) & ~15;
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
    int obs_size, vec_in, hidden, puffer_obs;
};

struct LumEncoderActivations {
    ConvActivations conv1, conv2, conv3;
    PrecisionTensor col_buf, mm_buf;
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
#ifdef ENV_BINDING_SRC
    ew->puffer_obs = g_lum_puffer_obs;
#else
    ew->puffer_obs = 0;
#endif
    conv_init(&ew->conv1, LM_TILE_CH, LM_C1_OC, 3, 1, LM_H, LM_W, true, 1);
    conv_init(&ew->conv2, LM_C1_OC,   LM_C2_OC, 3, 2, LM_C1_OH, LM_C1_OW, true, 1);
    conv_init(&ew->conv3, LM_C2_OC,   LM_C3_OC, 3, 2, LM_C2_OH, LM_C2_OW, true, 1);
    return ew;
}

static PrecisionTensor lum_encoder_forward(void* w, void* activations, PrecisionTensor input, cudaStream_t stream) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    LumEncoderActivations* a = (LumEncoderActivations*)activations;
    int B = input.shape[0];

    lum_tile_channels_kernel<<<grid_size(B * LM_TILE_N * LM_TILE_CH), BLOCK_SIZE, 0, stream>>>(
        a->tile_ch.data, input.data, B, ew->obs_size, ew->puffer_obs);
    lum_gemm_conv_fwd(&ew->conv1, &a->conv1, a->tile_ch.data, a->col_buf.data, a->mm_buf.data, B, false, stream);
    lum_gemm_conv_fwd(&ew->conv2, &a->conv2, a->conv1.out.data, a->col_buf.data, a->mm_buf.data, B, false, stream);
    lum_gemm_conv_fwd(&ew->conv3, &a->conv3, a->conv2.out.data, a->col_buf.data, a->mm_buf.data, B, true, stream);
    PrecisionTensor conv3_2d = {.data = a->conv3.out.data, .shape = {B, LM_CONV_FLAT}};
    nn_mm(&conv3_2d, &ew->conv_proj_w, &a->conv_proj, stream);
    enc_bias_relu_kernel<<<grid_size(B * LM_CONV_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->conv_proj.data, ew->conv_proj_b.data, B * LM_CONV_PROJ, LM_CONV_PROJ);

    lum_vec_gather_kernel<<<grid_size(B * ew->vec_in), BLOCK_SIZE, 0, stream>>>(
        a->vec_in.data, input.data, B, ew->obs_size, ew->vec_in);
    nn_mm(&a->vec_in, &ew->vec_w, &a->vec_proj, stream);
    enc_bias_relu_kernel<<<grid_size(B * LM_VEC_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->vec_proj.data, ew->vec_b.data, B * LM_VEC_PROJ, LM_VEC_PROJ);

    lum_concat2_kernel<<<grid_size(B * LM_CONCAT), BLOCK_SIZE, 0, stream>>>(
        a->concat.data, a->conv_proj.data, a->vec_proj.data, B);
    nn_mm(&a->concat, &ew->trunk_w, &a->out, stream);
    enc_bias_relu_kernel<<<grid_size(B * ew->hidden), BLOCK_SIZE, 0, stream>>>(
        a->out.data, ew->trunk_b.data, B * ew->hidden, ew->hidden);
    return a->out;
}

static void lum_encoder_backward(void* w, void* activations, PrecisionTensor grad, cudaStream_t stream) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    LumEncoderActivations* a = (LumEncoderActivations*)activations;
    int B = grad.shape[0], H = ew->hidden;

    enc_relu_backward_kernel<<<grid_size(B * H), BLOCK_SIZE, 0, stream>>>(grad.data, a->out.data, B * H);
    enc_bias_grad_kernel<<<H, 256, 0, stream>>>(a->trunk_bgrad.data, grad.data, B, H);
    nn_mm_tn(&grad, &a->concat, &a->trunk_wgrad, stream);
    nn_mm_nn(&grad, &ew->trunk_w, &a->grad_concat, stream);
    lum_split2_kernel<<<grid_size(B * LM_CONCAT), BLOCK_SIZE, 0, stream>>>(
        a->grad_conv_proj.data, a->grad_vec_proj.data, a->grad_concat.data, B);

    enc_relu_backward_kernel<<<grid_size(B * LM_VEC_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->grad_vec_proj.data, a->vec_proj.data, B * LM_VEC_PROJ);
    enc_bias_grad_kernel<<<LM_VEC_PROJ, 256, 0, stream>>>(a->vec_bgrad.data, a->grad_vec_proj.data, B, LM_VEC_PROJ);
    nn_mm_tn(&a->grad_vec_proj, &a->vec_in, &a->vec_wgrad, stream);

    enc_relu_backward_kernel<<<grid_size(B * LM_CONV_PROJ), BLOCK_SIZE, 0, stream>>>(
        a->grad_conv_proj.data, a->conv_proj.data, B * LM_CONV_PROJ);
    enc_bias_grad_kernel<<<LM_CONV_PROJ, 256, 0, stream>>>(
        a->conv_proj_bgrad.data, a->grad_conv_proj.data, B, LM_CONV_PROJ);
    PrecisionTensor conv3_2d = {.data = a->conv3.out.data, .shape = {B, LM_CONV_FLAT}};
    PrecisionTensor conv3_g2d = {.data = a->conv3.grad.data, .shape = {B, LM_CONV_FLAT}};
    nn_mm_tn(&a->grad_conv_proj, &conv3_2d, &a->conv_proj_wgrad, stream);
    nn_mm_nn(&a->grad_conv_proj, &ew->conv_proj_w, &conv3_g2d, stream);

    int n3 = B * LM_C3_OC * LM_C3_OH * LM_C3_OW;
    enc_relu_backward_kernel<<<grid_size(n3), BLOCK_SIZE, 0, stream>>>(a->conv3.grad.data, a->conv3.out.data, n3);
    enc_conv_bias_grad_nchw<<<LM_C3_OC, 256, 0, stream>>>(a->conv3.bgrad.data, a->conv3.grad.data, B, LM_C3_OC, LM_C3_OH * LM_C3_OW);
    lum_gemm_conv_bwd(&ew->conv3, &a->conv3, a->conv2.out.data, a->conv2.grad.data, a->col_buf.data, a->mm_buf.data, B, true, stream);

    int n2 = B * LM_C2_OC * LM_C2_OH * LM_C2_OW;
    enc_relu_backward_kernel<<<grid_size(n2), BLOCK_SIZE, 0, stream>>>(a->conv2.grad.data, a->conv2.out.data, n2);
    enc_bias_grad_kernel<<<LM_C2_OC, 256, 0, stream>>>(a->conv2.bgrad.data, a->conv2.grad.data, B * LM_C2_OH * LM_C2_OW, LM_C2_OC);
    lum_gemm_conv_bwd(&ew->conv2, &a->conv2, a->conv1.out.data, a->conv1.grad.data, a->col_buf.data, a->mm_buf.data, B, false, stream);

    int n1 = B * LM_C1_OC * LM_C1_OH * LM_C1_OW;
    enc_relu_backward_kernel<<<grid_size(n1), BLOCK_SIZE, 0, stream>>>(a->conv1.grad.data, a->conv1.out.data, n1);
    enc_bias_grad_kernel<<<LM_C1_OC, 256, 0, stream>>>(a->conv1.bgrad.data, a->conv1.grad.data, B * LM_C1_OH * LM_C1_OW, LM_C1_OC);
    lum_gemm_conv_bwd(&ew->conv1, &a->conv1, a->tile_ch.data, nullptr, a->col_buf.data, a->mm_buf.data, B, false, stream);
}

static void lum_encoder_init_weights(void* w, ulong* seed, cudaStream_t stream) {
    LumEncoderWeights* ew = (LumEncoderWeights*)w;
    conv_init_weights(&ew->conv1, seed, stream);
    conv_init_weights(&ew->conv2, seed, stream);
    conv_init_weights(&ew->conv3, seed, stream);
    nn_kaiming_init(&ew->conv_proj_w, std::sqrt(2.0f), (*seed)++, stream);
    cudaMemsetAsync(ew->conv_proj_b.data, 0, numel(ew->conv_proj_b.shape) * sizeof(precision_t), stream);
    nn_kaiming_init(&ew->vec_w, std::sqrt(2.0f), (*seed)++, stream);
    cudaMemsetAsync(ew->vec_b.data, 0, numel(ew->vec_b.shape) * sizeof(precision_t), stream);
    nn_kaiming_init(&ew->trunk_w, std::sqrt(2.0f), (*seed)++, stream);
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
    lum_conv_reg_train_gemm(&ew->conv1, &a->conv1, acts, grads, B_TT);
    lum_conv_reg_train_gemm(&ew->conv2, &a->conv2, acts, grads, B_TT);
    lum_conv_reg_train_gemm(&ew->conv3, &a->conv3, acts, grads, B_TT);

    int chunk = (B_TT < LM_CONV_CHUNK) ? B_TT : LM_CONV_CHUNK;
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
    int chunk = (B < LM_CONV_CHUNK) ? B : LM_CONV_CHUNK;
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

#endif // LUMINITE_NN_ENCODER_CU
