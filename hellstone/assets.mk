# Asset metadata generator and tests.
# Integration: add `include assets.mk` to hellstone/Makefile after SAN_CFLAGS.
# Also add src/assets/*.c to SRCS so libhellstone contains the reader.

ASSET_META_MANIFEST ?= /home/infatoshi/dev/luminite/out/cs/assets/manifest.jsonl
ASSET_META_ROOT ?= /home/infatoshi/dev/luminite/out/cs/assets
ASSET_META_REGISTRY ?= /home/infatoshi/dev/luminite/out/cs/registry/anvil.a.json
ASSET_META_DIR ?= /home/infatoshi/dev/luminite/out/hellstone/assets

ifeq ($(origin CFLAGS),undefined)
CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wno-unused-parameter -ffp-contract=off -Iinclude -Werror
endif
ifeq ($(origin SAN_CFLAGS),undefined)
SAN_CFLAGS := -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wno-unused-parameter -ffp-contract=off -Iinclude -fno-omit-frame-pointer \
	-Werror -fsanitize=address,undefined
endif
ifeq ($(origin OUT),undefined)
OUT := ../out/hellstone
endif
ifeq ($(origin COMPILE_CC),undefined)
COMPILE_CC := $(CC)
endif

ASSET_META_GEN := $(OUT)/asset_meta_gen
ASSET_META_TEST := $(OUT)/asset_meta_test
ASSET_META_GEN_SAN := $(OUT)/asset_meta_gen-asan
ASSET_META_TEST_SAN := $(OUT)/asset_meta_test-asan
ASSET_META_BIN := $(ASSET_META_DIR)/asset_meta.bin
ASSET_META_JSONL := $(ASSET_META_DIR)/asset_meta.jsonl
ASSET_META_SRC := src/assets/asset_meta.c
ASSET_META_HDR := include/terraria/asset_meta.h

.PHONY: asset-meta asset-meta-test

$(ASSET_META_GEN): tests/asset_meta_gen.c $(ASSET_META_SRC) $(ASSET_META_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/asset_meta_gen.c $(ASSET_META_SRC)

$(ASSET_META_TEST): tests/asset_meta_test.c $(ASSET_META_SRC) $(ASSET_META_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/asset_meta_test.c $(ASSET_META_SRC)

$(ASSET_META_GEN_SAN): tests/asset_meta_gen.c $(ASSET_META_SRC) $(ASSET_META_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(SAN_CFLAGS) -o $@ tests/asset_meta_gen.c $(ASSET_META_SRC)

$(ASSET_META_TEST_SAN): tests/asset_meta_test.c $(ASSET_META_SRC) $(ASSET_META_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(SAN_CFLAGS) -o $@ tests/asset_meta_test.c $(ASSET_META_SRC)

asset-meta: $(ASSET_META_GEN)
	@mkdir -p $(ASSET_META_DIR)
	$(ASSET_META_GEN) \
		--set manifest=$(ASSET_META_MANIFEST) \
		--set assets_root=$(ASSET_META_ROOT) \
		--set registry=$(ASSET_META_REGISTRY) \
		--set output_dir=$(ASSET_META_DIR)

asset-meta-test: asset-meta $(ASSET_META_TEST) $(ASSET_META_GEN_SAN) $(ASSET_META_TEST_SAN)
	$(ASSET_META_TEST) \
		--set gen=$(abspath $(ASSET_META_GEN)) \
		--set manifest=$(ASSET_META_MANIFEST) \
		--set assets_root=$(ASSET_META_ROOT) \
		--set registry=$(ASSET_META_REGISTRY) \
		--set output_dir=$(ASSET_META_DIR)
	ASAN_OPTIONS=detect_leaks=1 $(ASSET_META_TEST_SAN) \
		--set gen=$(abspath $(ASSET_META_GEN_SAN)) \
		--set manifest=$(ASSET_META_MANIFEST) \
		--set assets_root=$(ASSET_META_ROOT) \
		--set registry=$(ASSET_META_REGISTRY) \
		--set output_dir=$(ASSET_META_DIR)
