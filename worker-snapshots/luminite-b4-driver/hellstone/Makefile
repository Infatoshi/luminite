# hellstone: playable C engine tier (parallels netherite/magma).
# CPU reference backend first; CUDA/Metal raster backends land later.
# Float discipline: -ffp-contract=off so C matches the C# oracle bit-for-bit.

CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
          -Wno-unused-parameter -ffp-contract=off -Iinclude
OUT := ../out/hellstone
LDLIBS := -lm

SRCS := $(wildcard src/random/*.c src/unified_random/*.c src/world/*.c src/worldgen/*.c src/numeric/*.c src/sim/*.c src/rng/*.c)
TOOLS := random_dump unified_random_dump world_empty_dump worldgen_pass_dump worldgen_range
BINS := $(addprefix $(OUT)/,$(TOOLS))
TILE_STORE_TEST := $(OUT)/tile_store_test
NUMERIC_TEST := $(OUT)/numeric_test
SIM_POOL_TEST := $(OUT)/sim_pool_test
WORLDGEN_DRIVER_TEST := $(OUT)/worldgen_driver_test
SIM_OBJECT := $(OUT)/sim.o
SAN_CFLAGS := -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
              -Wno-unused-parameter -ffp-contract=off -Iinclude -fno-omit-frame-pointer

.PHONY: all test clean

all: $(BINS)

$(OUT)/%: tests/%.c $(SRCS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $< $(SRCS) $(LDLIBS)

$(TILE_STORE_TEST): tests/tile_store_test.c src/world/world.c include/terraria/world.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/tile_store_test.c src/world/world.c

$(NUMERIC_TEST): tests/numeric_test.c src/numeric/numeric.c include/terraria/numeric.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/numeric_test.c src/numeric/numeric.c $(LDLIBS)

$(SIM_OBJECT): src/sim/sim.c include/terraria/sim.h include/terraria/unified_random.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -c -o $@ src/sim/sim.c

$(SIM_POOL_TEST): tests/sim_pool_test.c $(SIM_OBJECT) src/unified_random/unified_random.c src/random/random.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/sim_pool_test.c $(SIM_OBJECT) \
		src/unified_random/unified_random.c src/random/random.c $(LDLIBS)

$(WORLDGEN_DRIVER_TEST): tests/worldgen_driver_test.c $(SRCS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_driver_test.c $(SRCS) $(LDLIBS)

# Pinned oracle-verified goldens (docs/DEVLOG.md seed entry, from the
# terraria.c archive three-way parity runs: raw headless oracle == C == runner).
# rc=0 pass, rc=1 real divergence. A hash that changed without an oracle
# re-derivation is a bug until proven otherwise.
test: all $(TILE_STORE_TEST) $(NUMERIC_TEST) $(SIM_POOL_TEST) $(WORLDGEN_DRIVER_TEST)
	@fail=0; \
	got=$$($(OUT)/world_empty_dump 100 50); \
	if [ "$$got" = 5b7351ad0f814fe5 ]; then echo "PASS world_empty 100x50 $$got"; \
	else echo "FAIL world_empty 100x50 got=$$got want=5b7351ad0f814fe5"; fail=1; fi; \
	got=$$($(OUT)/worldgen_pass_dump 12345 0 4200 1200); \
	if [ "$$got" = 7fd4bed929ce8365 ]; then echo "PASS worldgen pass0 s12345 $$got"; \
	else echo "FAIL worldgen pass0 s12345 got=$$got want=7fd4bed929ce8365"; fail=1; fi; \
	if $(TILE_STORE_TEST); then echo "PASS tile_store"; \
	else echo "FAIL tile_store"; fail=1; fi; \
	if $(NUMERIC_TEST); then echo "PASS numeric"; \
	else echo "FAIL numeric"; fail=1; fi; \
	if $(SIM_POOL_TEST); then echo "PASS sim_pool"; \
	else echo "FAIL sim_pool"; fail=1; fi; \
	if $(WORLDGEN_DRIVER_TEST); then echo "PASS worldgen_driver"; \
	else echo "FAIL worldgen_driver"; fail=1; fi; \
	if nm -u $(SIM_OBJECT) | grep -Eq "[[:space:]](malloc|calloc|realloc|free)$$"; then \
		echo "FAIL sim object imports an allocator"; fail=1; \
	else echo "PASS sim no allocator imports"; fi; \
	exit $$fail

.PHONY: test-san
test-san: $(SRCS) tests/worldgen_driver_test.c tests/worldgen_range.c
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -fsanitize=address -o $(OUT)/worldgen_driver_test.asan \
		tests/worldgen_driver_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -fsanitize=undefined -o $(OUT)/worldgen_driver_test.ubsan \
		tests/worldgen_driver_test.c $(SRCS) $(LDLIBS)
	$(OUT)/worldgen_driver_test.asan
	$(OUT)/worldgen_driver_test.ubsan
	@echo "PASS worldgen_driver sanitizers"

clean:
	rm -rf $(OUT)
