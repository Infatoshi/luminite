# nn.mk - Standalone native C++/CUDA RL, BC, Eval, and DAgger rules (zero Python).
# Included by csrc/Makefile; outputs live under $(OUT)/ (nn, luminite_record, merge_lbc).

NN_OBJ_DIR   := $(OUT)/obj-nn
NN_NVCC      ?= $(shell command -v nvcc 2>/dev/null || ([ -x /usr/local/cuda/bin/nvcc ] && echo /usr/local/cuda/bin/nvcc))
NN_CUDA_HOME ?= $(if $(NN_NVCC),$(abspath $(dir $(NN_NVCC))/..),/usr/local/cuda)
NN_CXX       ?= g++
NN_CCACHE    := $(shell command -v ccache 2>/dev/null)
NN_NVCC_CMD  := $(NN_CCACHE) $(NN_NVCC)
NN_CC_CMD    := $(NN_CCACHE) $(CC)

NN_ARCH      ?= native
NN_PRECISION ?= -DPRECISION_BF16
# Never pass -DNDEBUG: ppo.cu runs cudaGraphInstantiate/cudaGraphLaunch inside assert().
NN_NVCC_OPT  ?= -O3 --threads 0

NN_COMMA     := ,
NN_NCCL_INC  := $(firstword $(wildcard $(NCCL_DIR)/include/nccl.h /usr/include/nccl.h /usr/local/cuda/include/nccl.h))
NN_NCCL_LIB  := $(firstword $(wildcard $(NCCL_DIR)/lib/libnccl.so* $(NCCL_DIR)/lib64/libnccl.so* /usr/lib/x86_64-linux-gnu/libnccl.so* /usr/local/cuda/lib64/libnccl.so*))

NN_NCCL_IFL  := $(if $(NN_NCCL_INC),-I$(patsubst %/,%,$(dir $(NN_NCCL_INC))))
NN_NCCL_LFL  := $(if $(NN_NCCL_LIB),-L$(patsubst %/,%,$(dir $(NN_NCCL_LIB))) -Wl$(NN_COMMA)-rpath$(NN_COMMA)$(patsubst %/,%,$(dir $(NN_NCCL_LIB))))

NN_NVML_LFL  := $(if $(wildcard /usr/lib/x86_64-linux-gnu/libnvidia-ml.so),-lnvidia-ml,$(if $(wildcard /usr/lib/x86_64-linux-gnu/libnvidia-ml.so.1),-l:libnvidia-ml.so.1,-lnvidia-ml))
NN_OMP_LIB   := $(if $(shell ldconfig -p 2>/dev/null | grep 'libomp5\.so'),-lomp5,-lgomp)

NN_INC       := -Inn/src -Inn/env -Iinclude -Itests
NN_ENV_LIB   := $(OUT)/libluminite_env.so
NN_ENV_LDFL  := -L$(OUT) -lluminite_env -Wl,-rpath,$(abspath $(OUT))

NN_HELPERS   := $(NN_OBJ_DIR)/goexplore_archive.o $(NN_OBJ_DIR)/prog_aim.o
NN_DEPS      := $(wildcard nn/src/*.cu nn/src/*.h nn/src/*.hpp nn/env/*.c nn/env/*.h)
NN_TARGETS   := $(OUT)/nn $(OUT)/luminite_record $(OUT)/merge_lbc

.PHONY: nn nn-clean batch-render

nn: $(NN_TARGETS)

batch-render: $(OUT)/luminite_batch_render

$(NN_OBJ_DIR)/cuda_batch_render.o: render/cuda_batch_render.cu render/cuda_batch_render.h | $(NN_OBJ_DIR)
	@test -n "$(NN_NVCC)" || { echo "Error: nvcc not found" >&2; exit 1; }
	$(NN_NVCC_CMD) -c -arch=$(NN_ARCH) -Xcompiler -fPIC -std=c++17 \
		-Irender -I$(NN_CUDA_HOME)/include $(NN_NVCC_OPT) $< -o $@

$(NN_OBJ_DIR)/batch_render_pack.o: render/batch_render_pack.c render/cuda_batch_render.h include/terraria/mt_env.h | $(NN_OBJ_DIR)
	$(NN_CC_CMD) -c -std=c11 -O3 -Wall -Wextra -Werror -Irender -Iinclude $< -o $@

$(NN_OBJ_DIR)/batch_render_main.o: render/batch_render_main.c render/cuda_batch_render.h include/terraria/mt_env.h | $(NN_OBJ_DIR)
	$(NN_CC_CMD) -c -std=c11 -O3 -fopenmp -Wall -Wextra -Werror -Irender -Iinclude $< -o $@

$(OUT)/luminite_batch_render: $(NN_OBJ_DIR)/batch_render_main.o $(NN_OBJ_DIR)/batch_render_pack.o $(NN_OBJ_DIR)/cuda_batch_render.o $(NN_ENV_LIB)
	@mkdir -p $(OUT)
	$(NN_CXX) -fopenmp $(NN_OBJ_DIR)/batch_render_main.o $(NN_OBJ_DIR)/batch_render_pack.o $(NN_OBJ_DIR)/cuda_batch_render.o \
		$(NN_ENV_LDFL) -L$(NN_CUDA_HOME)/lib64 -lcudart -lm $(NN_OMP_LIB) -O3 -o $@

$(NN_OBJ_DIR):
	@mkdir -p $@

$(NN_OBJ_DIR)/%.o: nn/env/%.c | $(NN_OBJ_DIR)
	$(NN_CC_CMD) -c -O3 -fPIC -Wall -Wextra -Werror $(NN_INC) $< -o $@

$(NN_OBJ_DIR)/nn.o: nn/src/nn.cu $(NN_DEPS) | $(NN_OBJ_DIR)
	@test -n "$(NN_NVCC)" || { echo "Error: nvcc not found" >&2; exit 1; }
	$(NN_NVCC_CMD) -c -arch=$(NN_ARCH) -Xcompiler -fPIC \
		-Xcompiler=-D_GLIBCXX_USE_CXX11_ABI=1 \
		-Xcompiler=-DPLATFORM_DESKTOP \
		-std=c++17 $(NN_INC) \
		-I$(NN_CUDA_HOME)/include $(NN_NCCL_IFL) \
		-Xcompiler=-fopenmp -Xcompiler=-ffunction-sections -Xcompiler=-fdata-sections \
		-DENV_BINDING_SRC='"$(CURDIR)/nn/env/binding.c"' -DENV_NAME=luminite \
		$(NN_PRECISION) $(NN_NVCC_OPT) $< -o $@

$(OUT)/nn: $(NN_OBJ_DIR)/nn.o $(NN_HELPERS) $(NN_ENV_LIB)
	@mkdir -p $(OUT)
	$(NN_CXX) -fopenmp $(NN_OBJ_DIR)/nn.o $(NN_HELPERS) $(NN_ENV_LDFL) \
		-L$(NN_CUDA_HOME)/lib64 -L$(NN_CUDA_HOME)/lib64/stubs $(NN_NCCL_LFL) \
		-lcudart -lnccl $(NN_NVML_LFL) -lcublas -lcusolver -lcurand -lz \
		$(NN_OMP_LIB) -O3 -Wl,--gc-sections -o $@
	@$@ --help >/dev/null

$(OUT)/luminite_record: nn/env/luminite.c $(NN_HELPERS) $(NN_ENV_LIB)
	@mkdir -p $(OUT)
	$(NN_CC_CMD) -O3 -Wall -Wextra -Werror $(NN_INC) $< $(NN_HELPERS) $(NN_ENV_LDFL) -lm -lpthread -o $@

$(OUT)/merge_lbc: nn/merge_lbc.c
	@mkdir -p $(OUT)
	$(NN_CC_CMD) -std=c11 -O2 -Wall -Wextra -Werror $< -o $@

nn-clean:
	rm -rf $(NN_OBJ_DIR) $(NN_TARGETS) $(OUT)/luminite_batch_render
