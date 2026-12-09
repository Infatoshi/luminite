#!/usr/bin/env bash
# Build Luminite's self-contained native C/CUDA trainer (train/_C*.so + bc.cu).
# Zero external puffer6-* or raylib dependencies.
set -euo pipefail

TRAIN_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$TRAIN_DIR/.." && pwd)"
HELLSTONE_DIR="$REPO_ROOT/hellstone"
HELLSTONE_LIB_DIR="$REPO_ROOT/out/hellstone"

# Resolve Python interpreter (.venv in repo, worktree parent .venv, uv, or python3)
resolve_python() {
    if [ -n "${PYTHON_BIN:-}" ] && [ -x "$PYTHON_BIN" ]; then
        printf '%s\n' "$PYTHON_BIN"
        return 0
    fi
    if [ -x "$REPO_ROOT/.venv/bin/python" ]; then
        printf '%s\n' "$REPO_ROOT/.venv/bin/python"
        return 0
    fi
    local common_git parent_root
    common_git="$(git -C "$REPO_ROOT" rev-parse --git-common-dir 2>/dev/null || true)"
    if [ -n "$common_git" ]; then
        case "$common_git" in
            /*) parent_root="$(dirname "$common_git")" ;;
            *)  parent_root="$(cd "$REPO_ROOT/$common_git/.." 2>/dev/null && pwd || true)" ;;
        esac
        if [ -n "$parent_root" ] && [ -x "$parent_root/.venv/bin/python" ]; then
            printf '%s\n' "$parent_root/.venv/bin/python"
            return 0
        fi
    fi
    if command -v uv >/dev/null 2>&1; then
        local uv_py
        uv_py="$(uv run python -c 'import sys; print(sys.executable)' 2>/dev/null || true)"
        if [ -n "$uv_py" ] && [ -x "$uv_py" ]; then
            printf '%s\n' "$uv_py"
            return 0
        fi
    fi
    command -v python3
}

PYTHON_BIN="$(resolve_python)"
echo "[train] python: $PYTHON_BIN"

# Ensure libhellstone_env.so is built in ../out/hellstone/
if [ ! -f "$HELLSTONE_LIB_DIR/libhellstone_env.so" ]; then
    echo "[train] libhellstone_env.so missing; building via make -C hellstone mt-env-lib..."
    TOWN_ARG=()
    if [ -n "${TOWN_NAMES_JSON:-}" ]; then
        TOWN_ARG=(TOWN_NAMES_JSON="$TOWN_NAMES_JSON")
    elif [ -r "$REPO_ROOT/out/Town.json" ]; then
        TOWN_ARG=(TOWN_NAMES_JSON="$REPO_ROOT/out/Town.json")
    fi
    make -j"$(nproc 2>/dev/null || echo 8)" -C "$HELLSTONE_DIR" "${TOWN_ARG[@]}" mt-env-lib
fi

if [ ! -f "$HELLSTONE_LIB_DIR/libhellstone_env.so" ]; then
    echo "Error: $HELLSTONE_LIB_DIR/libhellstone_env.so not found" >&2
    exit 1
fi

# Locate CUDA, cuDNN, NCCL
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
for dir in /usr/local/cuda/include /usr/include /usr/include/x86_64-linux-gnu; do
    if [ -f "$dir/cudnn.h" ]; then CUDNN_IFLAG="-I$dir"; break; fi
done
for dir in /usr/local/cuda/lib64 /usr/lib/x86_64-linux-gnu; do
    if [ -f "$dir/libcudnn.so" ]; then CUDNN_LFLAG="-L$dir"; break; fi
done
if [ -z "$CUDNN_IFLAG" ]; then
    CUDNN_IFLAG="$("$PYTHON_BIN" -c "import nvidia.cudnn, os; print('-I' + os.path.join(nvidia.cudnn.__path__[0], 'include'))" 2>/dev/null || true)"
fi
if [ -z "$CUDNN_LFLAG" ]; then
    CUDNN_LFLAG="$("$PYTHON_BIN" -c "import nvidia.cudnn, os; print('-L' + os.path.join(nvidia.cudnn.__path__[0], 'lib'))" 2>/dev/null || true)"
fi

NCCL_IFLAG=""
NCCL_LFLAG=""
for dir in /usr/include /usr/local/cuda/include; do
    if [ -f "$dir/nccl.h" ]; then NCCL_IFLAG="-I$dir"; break; fi
done
for dir in /usr/lib/x86_64-linux-gnu /usr/local/cuda/lib64; do
    if [ -f "$dir/libnccl.so" ] || [ -f "$dir/libnccl.so.2" ]; then NCCL_LFLAG="-L$dir"; break; fi
done
if [ -z "$NCCL_IFLAG" ]; then
    NCCL_IFLAG="$("$PYTHON_BIN" -c "import nvidia.nccl, os; print('-I' + os.path.join(nvidia.nccl.__path__[0], 'include'))" 2>/dev/null || true)"
fi
if [ -z "$NCCL_LFLAG" ]; then
    NCCL_LFLAG="$("$PYTHON_BIN" -c "import nvidia.nccl, os; print('-L' + os.path.join(nvidia.nccl.__path__[0], 'lib'))" 2>/dev/null || true)"
fi

WHEEL_RPATH_FLAGS=()
for lib_flag in "$CUDNN_LFLAG" "$NCCL_LFLAG"; do
    if [[ "$lib_flag" == -L* ]]; then
        WHEEL_RPATH_FLAGS+=("-Wl,-rpath,${lib_flag#-L}")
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
export CCACHE_BASEDIR="$TRAIN_DIR"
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

PYTHON_INCLUDE="$("$PYTHON_BIN" -c "import sysconfig; print(sysconfig.get_path('include'))")"
PYBIND_INCLUDE="$("$PYTHON_BIN" -c "import pybind11; print(pybind11.get_include())")"
NUMPY_INCLUDE="$("$PYTHON_BIN" -c "import numpy; print(numpy.get_include())")"
EXT_SUFFIX="$("$PYTHON_BIN" -c "import sysconfig; print(sysconfig.get_config_var('EXT_SUFFIX'))")"

BUILD_DIR="$TRAIN_DIR/build"
OUTPUT="$TRAIN_DIR/_C${EXT_SUFFIX}"
mkdir -p "$BUILD_DIR"

ENV_INCLUDES=(
    -I"$TRAIN_DIR/src"
    -I"$TRAIN_DIR/env"
    -I"$HELLSTONE_DIR/include"
    -I"$HELLSTONE_DIR/tests"
)
ENV_LDFLAGS=(
    -L"$HELLSTONE_LIB_DIR"
    -lhellstone_env
    "-Wl,-rpath,$HELLSTONE_LIB_DIR"
)

echo "[train] compiling C env helpers (goexplore_archive.c, prog_aim.c)..."
EXTRA_OBJS=()
for src_f in "$TRAIN_DIR/env/goexplore_archive.c" "$TRAIN_DIR/env/prog_aim.c"; do
    obj_f="$BUILD_DIR/$(basename "${src_f%.c}").o"
    "${CC_CMD[@]}" -c -O3 -fPIC -Wall -Wextra -Werror \
        "${ENV_INCLUDES[@]}" "$src_f" -o "$obj_f"
    EXTRA_OBJS+=("$obj_f")
done

echo "[train] compiling native C/CUDA trainer + bc.cu ($ARCH)..."
"${NVCC_CMD[@]}" -c -arch="$ARCH" -Xcompiler -fPIC \
    -Xcompiler=-D_GLIBCXX_USE_CXX11_ABI=1 \
    -Xcompiler=-DNPY_NO_DEPRECATED_API=NPY_1_7_API_VERSION \
    -Xcompiler=-DPLATFORM_DESKTOP \
    -std=c++17 \
    "${ENV_INCLUDES[@]}" \
    -I"$PYTHON_INCLUDE" -I"$PYBIND_INCLUDE" -I"$NUMPY_INCLUDE" \
    -I"$CUDA_HOME/include" $CUDNN_IFLAG $NCCL_IFLAG \
    -Xcompiler=-fopenmp \
    -Xcompiler=-ffunction-sections \
    -Xcompiler=-fdata-sections \
    -DENV_BINDING_SRC="\"$TRAIN_DIR/env/binding.c\"" \
    -DENV_NAME=luminite \
    $PRECISION $NVCC_OPT \
    "$TRAIN_DIR/src/bindings.cu" -o "$BUILD_DIR/bindings.o"

echo "[train] linking $OUTPUT..."
"$CXX_BIN" -shared -fPIC -fopenmp \
    "$BUILD_DIR/bindings.o" "${EXTRA_OBJS[@]}" \
    "${ENV_LDFLAGS[@]}" \
    -L"$CUDA_HOME/lib64" -L"$CUDA_HOME/lib64/stubs" $CUDNN_LFLAG $NCCL_LFLAG \
    "${WHEEL_RPATH_FLAGS[@]}" \
    -lcudart -lnccl "$NVML_LFLAG" -lcublas -lcusolver -lcurand -lcudnn -lz \
    "$OMP_LIB" -O3 \
    -Bsymbolic-functions -Wl,--gc-sections \
    -o "$OUTPUT"

echo "[train] compiling standalone LBC1 recorder / C bench ($BUILD_DIR/luminite_record)..."
"${CC_CMD[@]}" -O3 -Wall -Wextra -Werror \
    "${ENV_INCLUDES[@]}" \
    "$TRAIN_DIR/env/luminite.c" "${EXTRA_OBJS[@]}" \
    "${ENV_LDFLAGS[@]}" \
    -lm -lpthread \
    -o "$BUILD_DIR/luminite_record"

# Emit thin executable wrapper train/bc invoking bc.py (backed by compiled bc.cu)
cat_bc_wrapper() {
    printf '#!/usr/bin/env bash\nset -euo pipefail\nDIR="$(cd "$(dirname "$0")" && pwd)"\nexec "%s" "$DIR/scripts/bc.py" "$@"\n' "$PYTHON_BIN" > "$TRAIN_DIR/bc"
    chmod +x "$TRAIN_DIR/bc"
}
cat_bc_wrapper

# Verify _C imports cleanly and exports bc_train (compiled from train/src/bc.cu)
PYTHONPATH="$REPO_ROOT" "$PYTHON_BIN" -c "from train import _C; assert hasattr(_C, 'create_pufferl') and hasattr(_C, 'bc_train'); print('[train] verified _C:', _C.__file__, 'env=' + _C.env_name, 'bc_train=OK')"
echo "[train] built: $OUTPUT, $BUILD_DIR/luminite_record, $TRAIN_DIR/bc"
