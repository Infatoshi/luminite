#!/usr/bin/env bash
# Build Luminite's standalone native C/CUDA trainer, eval, BC, and DAgger binary (out/csrc/luminite_nn).
# Zero Python, zero pybind11, zero numpy, zero .venv.
set -euo pipefail

NN_DIR="$(cd "$(dirname "$0")" && pwd)"
CSRC_DIR="$(cd "$NN_DIR/.." && pwd)"
REPO_ROOT="$(cd "$CSRC_DIR/.." && pwd)"
CSRC_LIB_DIR="$REPO_ROOT/out/csrc"

# Ensure libluminite_env.so is built in out/csrc/
if [ ! -f "$CSRC_LIB_DIR/libluminite_env.so" ]; then
    echo "[nn] libluminite_env.so missing; building via make -C csrc mt-env-lib..."
    TOWN_ARG=()
    if [ -n "${TOWN_NAMES_JSON:-}" ]; then
        TOWN_ARG=(TOWN_NAMES_JSON="$TOWN_NAMES_JSON")
    elif [ -r "$REPO_ROOT/out/Town.json" ]; then
        TOWN_ARG=(TOWN_NAMES_JSON="$REPO_ROOT/out/Town.json")
    fi
    make -j"$(nproc 2>/dev/null || echo 8)" -C "$CSRC_DIR" "${TOWN_ARG[@]}" mt-env-lib
fi

if [ ! -f "$CSRC_LIB_DIR/libluminite_env.so" ]; then
    echo "Error: $CSRC_LIB_DIR/libluminite_env.so not found" >&2
    exit 1
fi

# Locate CUDA, cuDNN, NCCL (system paths or optional CUDNN_DIR / NCCL_DIR)
NVCC_BIN="$(command -v nvcc || true)"
if [ -z "$NVCC_BIN" ] && [ -x "/usr/local/cuda/bin/nvcc" ]; then
    NVCC_BIN="/usr/local/cuda/bin/nvcc"
fi
if [ -z "$NVCC_BIN" ]; then
    echo "Error: nvcc not found (install CUDA Toolkit or add nvcc to PATH)" >&2
    exit 1
fi
CUDA_HOME="${CUDA_HOME:-${CUDA_PATH:-$(dirname "$(dirname "$NVCC_BIN")")}}"

CUDNN_IFLAG=""
CUDNN_LFLAG=""
for dir in "${CUDNN_DIR:+$CUDNN_DIR/include}" /usr/local/cuda/include /usr/include /usr/include/x86_64-linux-gnu; do
    if [ -n "$dir" ] && [ -f "$dir/cudnn.h" ]; then CUDNN_IFLAG="-I$dir"; break; fi
done
for dir in "${CUDNN_DIR:+$CUDNN_DIR/lib}" "${CUDNN_DIR:+$CUDNN_DIR/lib64}" /usr/local/cuda/lib64 /usr/lib/x86_64-linux-gnu; do
    if [ -n "$dir" ] && { [ -f "$dir/libcudnn.so" ] || [ -f "$dir/libcudnn.so.9" ]; }; then CUDNN_LFLAG="-L$dir"; break; fi
done

NCCL_IFLAG=""
NCCL_LFLAG=""
for dir in "${NCCL_DIR:+$NCCL_DIR/include}" /usr/include /usr/local/cuda/include; do
    if [ -n "$dir" ] && [ -f "$dir/nccl.h" ]; then NCCL_IFLAG="-I$dir"; break; fi
done
for dir in "${NCCL_DIR:+$NCCL_DIR/lib}" "${NCCL_DIR:+$NCCL_DIR/lib64}" /usr/lib/x86_64-linux-gnu /usr/local/cuda/lib64; do
    if [ -n "$dir" ] && { [ -f "$dir/libnccl.so" ] || [ -f "$dir/libnccl.so.2" ]; }; then NCCL_LFLAG="-L$dir"; break; fi
done

EXTRA_RPATH_FLAGS=()
for lib_flag in "$CUDNN_LFLAG" "$NCCL_LFLAG"; do
    if [[ "$lib_flag" == -L* ]]; then
        EXTRA_RPATH_FLAGS+=("-Wl,-rpath,${lib_flag#-L}")
    fi
done

NVML_LFLAG="-lnvidia-ml"
if [ ! -f /usr/lib/x86_64-linux-gnu/libnvidia-ml.so ] && [ -f /usr/lib/x86_64-linux-gnu/libnvidia-ml.so.1 ]; then
    NVML_LFLAG="-l:libnvidia-ml.so.1"
fi

OMP_LIB="-lgomp"
if ldconfig -p 2>/dev/null | grep -q 'libomp5\.so'; then
    OMP_LIB="-lomp5"
fi

export CCACHE_DIR="${CCACHE_DIR:-$HOME/.ccache}"
export CCACHE_BASEDIR="$NN_DIR"
export CCACHE_COMPILERCHECK=content
if command -v ccache >/dev/null 2>&1; then
    NVCC_CMD=(ccache "$NVCC_BIN")
    CC_CMD=(ccache "${CC:-clang}")
else
    NVCC_CMD=("$NVCC_BIN")
    CC_CMD=("${CC:-clang}")
fi
CXX_BIN="${CXX:-g++}"

ARCH="${NVCC_ARCH:-native}"
PRECISION="${PRECISION:--DPRECISION_BF16}"
# NEVER pass -DNDEBUG: pufferlib.cu executes cudaGraphInstantiate/cudaGraphLaunch inside assert()!
NVCC_OPT="-O3 --threads 0"

BUILD_DIR="$NN_DIR/build"
OUTPUT="$CSRC_LIB_DIR/luminite_nn"
mkdir -p "$BUILD_DIR" "$CSRC_LIB_DIR"

ENV_INCLUDES=(
    -I"$NN_DIR/src"
    -I"$NN_DIR/env"
    -I"$CSRC_DIR/include"
    -I"$CSRC_DIR/tests"
)
ENV_LDFLAGS=(
    -L"$CSRC_LIB_DIR"
    -lluminite_env
    "-Wl,-rpath,$CSRC_LIB_DIR"
)

echo "[nn] compiling C env helpers (goexplore_archive.c, prog_aim.c)..."
EXTRA_OBJS=()
for src_f in "$NN_DIR/env/goexplore_archive.c" "$NN_DIR/env/prog_aim.c"; do
    obj_f="$BUILD_DIR/$(basename "${src_f%.c}").o"
    "${CC_CMD[@]}" -c -O3 -fPIC -Wall -Wextra -Werror \
        "${ENV_INCLUDES[@]}" "$src_f" -o "$obj_f"
    EXTRA_OBJS+=("$obj_f")
done

echo "[nn] compiling standalone C++/CUDA trainer + eval + bc ($ARCH, zero Python)..."
"${NVCC_CMD[@]}" -c -arch="$ARCH" -Xcompiler -fPIC \
    -Xcompiler=-D_GLIBCXX_USE_CXX11_ABI=1 \
    -Xcompiler=-DPLATFORM_DESKTOP \
    -std=c++17 \
    "${ENV_INCLUDES[@]}" \
    -I"$CUDA_HOME/include" $CUDNN_IFLAG $NCCL_IFLAG \
    -Xcompiler=-fopenmp \
    -Xcompiler=-ffunction-sections \
    -Xcompiler=-fdata-sections \
    -DENV_BINDING_SRC="\"$NN_DIR/env/binding.c\"" \
    -DENV_NAME=luminite \
    $PRECISION $NVCC_OPT \
    "$NN_DIR/src/luminite_nn.cu" -o "$BUILD_DIR/luminite_nn.o"

echo "[nn] linking $OUTPUT..."
"$CXX_BIN" -fopenmp \
    "$BUILD_DIR/luminite_nn.o" "${EXTRA_OBJS[@]}" \
    "${ENV_LDFLAGS[@]}" \
    -L"$CUDA_HOME/lib64" -L"$CUDA_HOME/lib64/stubs" $CUDNN_LFLAG $NCCL_LFLAG \
    "${EXTRA_RPATH_FLAGS[@]}" \
    -lcudart -lnccl "$NVML_LFLAG" -lcublas -lcusolver -lcurand -lcudnn -lz \
    "$OMP_LIB" -O3 -Wl,--gc-sections \
    -o "$OUTPUT"

echo "[nn] compiling standalone LBC1 recorder ($CSRC_LIB_DIR/luminite_record) and merge_lbc ($CSRC_LIB_DIR/merge_lbc)..."
"${CC_CMD[@]}" -O3 -Wall -Wextra -Werror \
    "${ENV_INCLUDES[@]}" \
    "$NN_DIR/env/luminite.c" "${EXTRA_OBJS[@]}" \
    "${ENV_LDFLAGS[@]}" \
    -lm -lpthread \
    -o "$CSRC_LIB_DIR/luminite_record"
"${CC_CMD[@]}" -std=c11 -O2 -Wall -Wextra -Werror \
    "$NN_DIR/merge_lbc.c" -o "$CSRC_LIB_DIR/merge_lbc"

"$OUTPUT" --help >/dev/null
echo "[nn] built (zero Python): $OUTPUT, $CSRC_LIB_DIR/luminite_record, $CSRC_LIB_DIR/merge_lbc"
