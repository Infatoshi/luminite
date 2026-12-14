# Native C/CUDA RL, BC, Eval, and DAgger build (zero Python).

REPO_ROOT    := $(abspath ../..)
CSRC_DIR     := $(abspath ..)
OUT_DIR      := $(REPO_ROOT)/out/csrc
BUILD_DIR    := build

NVCC         ?= $(shell command -v nvcc 2>/dev/null || ([ -x /usr/local/cuda/bin/nvcc ] && echo /usr/local/cuda/bin/nvcc))
CUDA_HOME    ?= $(if $(NVCC),$(abspath $(dir $(NVCC))/..),/usr/local/cuda)
CC           ?= clang
CXX          ?= g++
CCACHE       := $(shell command -v ccache 2>/dev/null)
NVCC_CMD     := $(CCACHE) $(NVCC)
CC_CMD       := $(CCACHE) $(CC)

ARCH         ?= native
PRECISION    ?= -DPRECISION_BF16
# Never pass -DNDEBUG: pufferlib.cu runs cudaGraphInstantiate/cudaGraphLaunch inside assert().
NVCC_OPT     ?= -O3 --threads 0

CUDNN_INC    := $(firstword $(wildcard $(CUDNN_DIR)/include/cudnn.h /usr/local/cuda/include/cudnn.h /usr/include/cudnn.h /usr/include/x86_64-linux-gnu/cudnn.h))
CUDNN_LIB    := $(firstword $(wildcard $(CUDNN_DIR)/lib/libcudnn.so* $(CUDNN_DIR)/lib64/libcudnn.so* /usr/local/cuda/lib64/libcudnn.so* /usr/lib/x86_64-linux-gnu/libcudnn.so*))
NCCL_INC     := $(firstword $(wildcard $(NCCL_DIR)/include/nccl.h /usr/include/nccl.h /usr/local/cuda/include/nccl.h))
NCCL_LIB     := $(firstword $(wildcard $(NCCL_DIR)/lib/libnccl.so* $(NCCL_DIR)/lib64/libnccl.so* /usr/lib/x86_64-linux-gnu/libnccl.so* /usr/local/cuda/lib64/libnccl.so*))

COMMA        := ,
CUDNN_IFLAG  := $(if $(CUDNN_INC),-I$(patsubst %/,%,$(dir $(CUDNN_INC))))
CUDNN_LFLAG  := $(if $(CUDNN_LIB),-L$(patsubst %/,%,$(dir $(CUDNN_LIB))) -Wl$(COMMA)-rpath$(COMMA)$(patsubst %/,%,$(dir $(CUDNN_LIB))))
NCCL_IFLAG   := $(if $(NCCL_INC),-I$(patsubst %/,%,$(dir $(NCCL_INC))))
NCCL_LFLAG   := $(if $(NCCL_LIB),-L$(patsubst %/,%,$(dir $(NCCL_LIB))) -Wl$(COMMA)-rpath$(COMMA)$(patsubst %/,%,$(dir $(NCCL_LIB))))

NVML_LFLAG   := $(if $(wildcard /usr/lib/x86_64-linux-gnu/libnvidia-ml.so),-lnvidia-ml,$(if $(wildcard /usr/lib/x86_64-linux-gnu/libnvidia-ml.so.1),-l:libnvidia-ml.so.1,-lnvidia-ml))
OMP_LIB      := $(if $(shell ldconfig -p 2>/dev/null | grep 'libomp5\.so'),-lomp5,-lgomp)

ENV_INC      := -Isrc -Ienv -I$(CSRC_DIR)/include -I$(CSRC_DIR)/tests
ENV_LIB      := $(OUT_DIR)/libluminite_env.so
ENV_LDFLAGS  := -L$(OUT_DIR) -lluminite_env -Wl,-rpath,$(OUT_DIR)

HELPER_OBJS  := $(BUILD_DIR)/goexplore_archive.o $(BUILD_DIR)/prog_aim.o
NN_DEPS      := $(wildcard src/*.cu src/*.h src/*.hpp env/*.c env/*.h)
TARGETS      := $(OUT_DIR)/nn $(OUT_DIR)/luminite_record $(OUT_DIR)/merge_lbc

.PHONY: all clean

all: $(TARGETS)

$(BUILD_DIR) $(OUT_DIR):
	@mkdir -p $@

$(BUILD_DIR)/%.o: env/%.c | $(BUILD_DIR)
	$(CC_CMD) -c -O3 -fPIC -Wall -Wextra -Werror $(ENV_INC) $< -o $@

$(BUILD_DIR)/nn.o: src/nn.cu $(NN_DEPS) | $(BUILD_DIR)
	@test -n "$(NVCC)" || { echo "Error: nvcc not found" >&2; exit 1; }
	$(NVCC_CMD) -c -arch=$(ARCH) -Xcompiler -fPIC \
		-Xcompiler=-D_GLIBCXX_USE_CXX11_ABI=1 \
		-Xcompiler=-DPLATFORM_DESKTOP \
		-std=c++17 $(ENV_INC) \
		-I$(CUDA_HOME)/include $(CUDNN_IFLAG) $(NCCL_IFLAG) \
		-Xcompiler=-fopenmp -Xcompiler=-ffunction-sections -Xcompiler=-fdata-sections \
		-DENV_BINDING_SRC='"$(CURDIR)/env/binding.c"' -DENV_NAME=luminite \
		$(PRECISION) $(NVCC_OPT) $< -o $@

$(OUT_DIR)/nn: $(BUILD_DIR)/nn.o $(HELPER_OBJS) $(ENV_LIB) | $(OUT_DIR)
	$(CXX) -fopenmp $(BUILD_DIR)/nn.o $(HELPER_OBJS) $(ENV_LDFLAGS) \
		-L$(CUDA_HOME)/lib64 -L$(CUDA_HOME)/lib64/stubs $(CUDNN_LFLAG) $(NCCL_LFLAG) \
		-lcudart -lnccl $(NVML_LFLAG) -lcublas -lcusolver -lcurand -lcudnn -lz \
		$(OMP_LIB) -O3 -Wl,--gc-sections -o $@
	@$@ --help >/dev/null

$(OUT_DIR)/luminite_record: env/luminite.c $(HELPER_OBJS) $(ENV_LIB) | $(OUT_DIR)
	$(CC_CMD) -O3 -Wall -Wextra -Werror $(ENV_INC) $< $(HELPER_OBJS) $(ENV_LDFLAGS) -lm -lpthread -o $@

$(OUT_DIR)/merge_lbc: merge_lbc.c | $(OUT_DIR)
	$(CC_CMD) -std=c11 -O2 -Wall -Wextra -Werror $< -o $@

clean:
	rm -rf $(BUILD_DIR) $(TARGETS)
