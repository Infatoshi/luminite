# hellstone: playable C engine tier (parallels netherite/magma).
# CPU reference backend first; CUDA/Metal raster backends land later.
# Float discipline: -ffp-contract=off so C matches the C# oracle bit-for-bit.

CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
          -Wno-unused-parameter -ffp-contract=off -Iinclude
OUT := ../out/hellstone
LDLIBS := -lm

CK_SRCS := src/checkpoint/checkpoint.c
SRCS := $(wildcard src/random/*.c src/unified_random/*.c src/world/*.c src/worldgen/*.c src/numeric/*.c src/sim/*.c src/rng/*.c) $(CK_SRCS)
WG_SCHEMA := src/worldgen/schema_bind.inc src/worldgen/schema_writable.inc \
	       src/worldgen/schema_unobserved_writable.inc \
	       src/worldgen/schema_invariant.inc \
             src/checkpoint/section_fields.inc
TOOLS := random_dump unified_random_dump world_empty_dump worldgen_pass_dump checkpoint_load worldgen_range worldgen_accept
BINS := $(addprefix $(OUT)/,$(TOOLS))
TILE_STORE_TEST := $(OUT)/tile_store_test
NUMERIC_TEST := $(OUT)/numeric_test
SIM_POOL_TEST := $(OUT)/sim_pool_test
CHECKPOINT_TEST := $(OUT)/checkpoint_test
GEN_SECTION_FIELDS := $(OUT)/gen_section_fields
GEN_SCHEMA_INC := src/worldgen/gen_schema_inc.py
WG_SCHEMA_MAP := src/worldgen/schema_map.json
UV_PYTHON := uv run --no-project python
HARDENED_SCHEMA := /home/infatoshi/dev/luminite/out/cs/b2-hardening/schema/luminite-checkpoint.schema.bin
HARDENED_PACKED := /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b000/sections
WORLDGEN_DRIVER_TEST := $(OUT)/worldgen_driver_test
TERRAIN_DUNES_TEST := $(OUT)/terrain_dunes_test
WORLDGEN_PILOT_TEST := $(OUT)/worldgen_pilot
WORLDGEN_ACCEPT := $(OUT)/worldgen_accept
WORLDGEN_ACCEPT_TEST := $(OUT)/worldgen_accept_test
WORLDGEN_OCEAN_SAND_TEST := $(OUT)/worldgen_ocean_sand_test
WORLDGEN_DIRT_WALL_BACKGROUNDS_TEST := $(OUT)/worldgen_dirt_wall_backgrounds_test
WORLDGEN_SAND_PATCHES_TEST := $(OUT)/worldgen_sand_patches_test
WORLDGEN_TERRAIN_RUNNERS_TEST := $(OUT)/worldgen_terrain_runners_test
WORLDGEN_TILE_RULES_TEST := $(OUT)/worldgen_tile_rules_test
WORLDGEN_QUERIES_TEST := $(OUT)/worldgen_queries_test
WORLDGEN_TUNNELS_TEST := $(OUT)/worldgen_tunnels_test
WORLDGEN_MOUNT_CAVES_TEST := $(OUT)/worldgen_mount_caves_test
DIRT_ROCK_WALL_RUNNER_TEST := $(OUT)/dirt_rock_wall_runner_test
WOOD_TREE_WALLS_TEST := $(OUT)/wood_tree_walls_test
MUDS_WALLS_IN_JUNGLE_TEST := $(OUT)/muds_walls_in_jungle_test
WALL_FRAME_TEST := $(OUT)/wall_frame_test
PLACE_WALL_TEST := $(OUT)/place_wall_test
WORLDGEN_MUSHROOMS_TEST := $(OUT)/worldgen_accept_ov_OV-PASS-092
SIM_OBJECT := $(OUT)/sim.o
SAN_CFLAGS := -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
              -Wno-unused-parameter -ffp-contract=off -Iinclude -fno-omit-frame-pointer

.PHONY: all test schema-inc schema-wg schema-wg-check pilot pilot-san test-san accept accept-san clean

all: schema-wg-check $(BINS)

$(OUT)/%: tests/%.c $(SRCS) $(WG_SCHEMA)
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

$(OUT)/checkpoint_load: tests/checkpoint_load.c $(CK_SRCS) src/world/world.c \
		src/unified_random/unified_random.c src/random/random.c \
		include/terraria/checkpoint.h include/terraria/world.h \
		src/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/checkpoint_load.c $(CK_SRCS) src/world/world.c \
		src/unified_random/unified_random.c src/random/random.c $(LDLIBS)

$(CHECKPOINT_TEST): tests/checkpoint_test.c $(CK_SRCS) src/world/world.c \
		src/unified_random/unified_random.c src/random/random.c \
		include/terraria/checkpoint.h include/terraria/world.h \
		src/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DTR_CK_TESTING -o $@ tests/checkpoint_test.c $(CK_SRCS) src/world/world.c \
		src/unified_random/unified_random.c src/random/random.c $(LDLIBS)

$(GEN_SECTION_FIELDS): src/checkpoint/gen_section_fields.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ src/checkpoint/gen_section_fields.c

schema-inc: $(GEN_SECTION_FIELDS)
	$(GEN_SECTION_FIELDS) $(HARDENED_SCHEMA) $(HARDENED_PACKED) src/checkpoint/section_fields.inc

# schema_*.inc are generated from schema_map.json. Never hand-edit them.
schema-wg:
	@mkdir -p $(OUT)/schema-wg-a $(OUT)/schema-wg-b
	$(UV_PYTHON) $(GEN_SCHEMA_INC) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(OUT)/schema-wg-a $(HARDENED_PACKED)
	$(UV_PYTHON) $(GEN_SCHEMA_INC) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(OUT)/schema-wg-b $(HARDENED_PACKED)
	@for f in schema_bind.inc schema_writable.inc schema_unobserved_writable.inc schema_invariant.inc; do \
		cmp -s $(OUT)/schema-wg-a/$$f $(OUT)/schema-wg-b/$$f || { echo "FAIL schema-wg $$f not byte-identical"; exit 1; }; \
		cp $(OUT)/schema-wg-a/$$f src/worldgen/$$f; \
	done
	$(UV_PYTHON) $(GEN_SCHEMA_INC) selftest $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(HARDENED_PACKED)
	@echo "PASS schema-wg byte-identical regenerate"

schema-wg-check:
	@mkdir -p $(OUT)/schema-wg-check-a $(OUT)/schema-wg-check-b
	$(UV_PYTHON) $(GEN_SCHEMA_INC) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(OUT)/schema-wg-check-a $(HARDENED_PACKED)
	$(UV_PYTHON) $(GEN_SCHEMA_INC) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(OUT)/schema-wg-check-b $(HARDENED_PACKED)
	@for f in schema_bind.inc schema_writable.inc schema_unobserved_writable.inc schema_invariant.inc; do \
		cmp -s $(OUT)/schema-wg-check-a/$$f $(OUT)/schema-wg-check-b/$$f || { echo "FAIL schema-wg-check $$f not byte-identical"; exit 1; }; \
		cmp -s $(OUT)/schema-wg-check-a/$$f src/worldgen/$$f || { echo "FAIL schema-wg-check stale src/worldgen/$$f; run make schema-wg"; exit 1; }; \
	done
	$(UV_PYTHON) $(GEN_SCHEMA_INC) selftest $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(HARDENED_PACKED)
	@echo "PASS schema-wg-check generated files current"

$(WORLDGEN_DRIVER_TEST): tests/worldgen_driver_test.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_driver_test.c $(SRCS) $(LDLIBS)

$(TERRAIN_DUNES_TEST): tests/terrain_dunes_test.c \
		src/worldgen/terrain_pass.c src/worldgen/dunes_pass.c \
		src/rng/rng_stream.c src/world/world.c src/numeric/numeric.c \
		src/unified_random/unified_random.c src/random/random.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/terrain_dunes_test.c \
		src/worldgen/terrain_pass.c src/worldgen/dunes_pass.c \
		src/rng/rng_stream.c src/world/world.c src/numeric/numeric.c \
		src/unified_random/unified_random.c src/random/random.c $(LDLIBS)

$(WORLDGEN_PILOT_TEST): tests/worldgen_pilot.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pilot.c $(SRCS) $(LDLIBS)

$(WORLDGEN_ACCEPT): tests/worldgen_accept.c tests/worldgen_accept_lib.c \
		tests/worldgen_accept.h $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Itests -o $@ tests/worldgen_accept.c \
		tests/worldgen_accept_lib.c $(SRCS) $(LDLIBS)

$(WORLDGEN_ACCEPT_TEST): tests/worldgen_accept_test.c tests/worldgen_accept_lib.c \
		tests/worldgen_accept.h $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Itests -o $@ tests/worldgen_accept_test.c \
		tests/worldgen_accept_lib.c $(SRCS) $(LDLIBS)

$(WORLDGEN_SAND_PATCHES_TEST): tests/worldgen_sand_patches_test.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_sand_patches_test.c $(SRCS) $(LDLIBS)

$(WORLDGEN_TILE_RULES_TEST): tests/worldgen_tile_rules_test.c src/worldgen/worldgen_tile_rules.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_tile_rules_test.c src/worldgen/worldgen_tile_rules.c

$(WORLDGEN_QUERIES_TEST): tests/worldgen_queries_test.c src/worldgen/worldgen_queries.c src/world/world.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_queries_test.c src/worldgen/worldgen_queries.c src/world/world.c

$(WORLDGEN_TERRAIN_RUNNERS_TEST): tests/worldgen_terrain_runners_test.c \
		src/worldgen/terrain_runners.c src/worldgen/worldgen_tile_rules.c \
		src/worldgen/place_wall.c src/worldgen/wall_frame.c \
		src/worldgen/worldgen_queries.c \
		src/world/world.c src/numeric/numeric.c src/rng/rng_stream.c \
		src/unified_random/unified_random.c src/random/random.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_terrain_runners_test.c \
		src/worldgen/terrain_runners.c src/worldgen/worldgen_tile_rules.c \
		src/worldgen/place_wall.c src/worldgen/wall_frame.c \
		src/worldgen/worldgen_queries.c \
		src/world/world.c src/numeric/numeric.c src/rng/rng_stream.c \
		src/unified_random/unified_random.c src/random/random.c $(LDLIBS)

$(WORLDGEN_TUNNELS_TEST): tests/worldgen_tunnels_test.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_tunnels_test.c $(SRCS) $(LDLIBS)

$(WORLDGEN_MOUNT_CAVES_TEST): tests/worldgen_mount_caves_test.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_mount_caves_test.c $(SRCS) $(LDLIBS)

$(DIRT_ROCK_WALL_RUNNER_TEST): tests/dirt_rock_wall_runner_test.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/dirt_rock_wall_runner_test.c $(SRCS) $(LDLIBS)

$(WOOD_TREE_WALLS_TEST): tests/wood_tree_walls_test.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/wood_tree_walls_test.c $(SRCS) $(LDLIBS)

$(MUDS_WALLS_IN_JUNGLE_TEST): tests/muds_walls_in_jungle_test.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/muds_walls_in_jungle_test.c $(SRCS) $(LDLIBS)

$(PLACE_WALL_TEST): tests/place_wall_test.c $(SRCS) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/place_wall_test.c $(SRCS) $(LDLIBS)

# Pinned oracle-verified goldens (docs/DEVLOG.md seed entry, from the
# terraria.c archive three-way parity runs: raw headless oracle == C == runner).
# rc=0 pass, rc=1 real divergence. A hash that changed without an oracle
# re-derivation is a bug until proven otherwise.
test: all $(TILE_STORE_TEST) $(NUMERIC_TEST) $(SIM_POOL_TEST) $(CHECKPOINT_TEST) \
		$(WORLDGEN_DRIVER_TEST) $(TERRAIN_DUNES_TEST) $(WORLDGEN_ACCEPT_TEST) \
		$(WORLDGEN_OCEAN_SAND_TEST) $(WORLDGEN_DIRT_WALL_BACKGROUNDS_TEST) \
		$(WORLDGEN_SAND_PATCHES_TEST) $(WORLDGEN_TERRAIN_RUNNERS_TEST) \
		$(WORLDGEN_TILE_RULES_TEST) $(WORLDGEN_QUERIES_TEST) \
		$(WORLDGEN_TUNNELS_TEST) $(WORLDGEN_MOUNT_CAVES_TEST) \
		$(DIRT_ROCK_WALL_RUNNER_TEST) $(WOOD_TREE_WALLS_TEST) \
		$(MUDS_WALLS_IN_JUNGLE_TEST) $(WALL_FRAME_TEST) $(PLACE_WALL_TEST) \
		$(WORLDGEN_MUSHROOMS_TEST)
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
	if $(CHECKPOINT_TEST); then echo "PASS checkpoint"; \
	else echo "FAIL checkpoint"; fail=1; fi; \
	if $(WORLDGEN_DRIVER_TEST); then echo "PASS worldgen_driver"; \
	else echo "FAIL worldgen_driver"; fail=1; fi; \
	if $(TERRAIN_DUNES_TEST); then echo "PASS terrain_dunes"; \
	else echo "FAIL terrain_dunes"; fail=1; fi; \
	if $(WORLDGEN_ACCEPT_TEST); then echo "PASS worldgen_accept"; \
	else echo "FAIL worldgen_accept"; fail=1; fi; \
	if $(WORLDGEN_OCEAN_SAND_TEST); then echo "PASS worldgen_ocean_sand"; \
	else echo "FAIL worldgen_ocean_sand"; fail=1; fi; \
	if $(WORLDGEN_DIRT_WALL_BACKGROUNDS_TEST); then echo "PASS worldgen_dirt_wall_backgrounds"; \
	else echo "FAIL worldgen_dirt_wall_backgrounds"; fail=1; fi; \
	if $(WORLDGEN_SAND_PATCHES_TEST); then echo "PASS worldgen_sand_patches"; \
	else echo "FAIL worldgen_sand_patches"; fail=1; fi; \
	if $(WORLDGEN_TERRAIN_RUNNERS_TEST); then echo "PASS worldgen_terrain_runners"; \
	else echo "FAIL worldgen_terrain_runners"; fail=1; fi; \
	if $(WORLDGEN_TILE_RULES_TEST); then echo "PASS worldgen_tile_rules"; \
	else echo "FAIL worldgen_tile_rules"; fail=1; fi; \
	if $(WORLDGEN_QUERIES_TEST); then echo "PASS worldgen_queries"; \
	else echo "FAIL worldgen_queries"; fail=1; fi; \
	if $(WORLDGEN_TUNNELS_TEST); then echo "PASS worldgen_tunnels"; \
	else echo "FAIL worldgen_tunnels"; fail=1; fi; \
	if $(WORLDGEN_MOUNT_CAVES_TEST); then echo "PASS worldgen_mount_caves"; \
	else echo "FAIL worldgen_mount_caves"; fail=1; fi; \
	if $(DIRT_ROCK_WALL_RUNNER_TEST); then echo "PASS dirt_rock_wall_runner"; \
	else echo "FAIL dirt_rock_wall_runner"; fail=1; fi; \
	if $(WOOD_TREE_WALLS_TEST); then echo "PASS wood_tree_walls"; \
	else echo "FAIL wood_tree_walls"; fail=1; fi; \
	if $(MUDS_WALLS_IN_JUNGLE_TEST); then echo "PASS muds_walls_in_jungle"; \
	else echo "FAIL muds_walls_in_jungle"; fail=1; fi; \
	if $(WALL_FRAME_TEST); then echo "PASS wall_frame"; \
	else echo "FAIL wall_frame"; fail=1; fi; \
	if $(PLACE_WALL_TEST); then echo "PASS place_wall"; \
	else echo "FAIL place_wall"; fail=1; fi; \
	if $(WORLDGEN_MUSHROOMS_TEST); then echo "PASS worldgen_mushrooms"; \
	else echo "FAIL worldgen_mushrooms"; fail=1; fi; \
	if nm -u $(SIM_OBJECT) | grep -Eq "[[:space:]](malloc|calloc|realloc|free)$$"; then \
		echo "FAIL sim object imports an allocator"; fail=1; \
	else echo "PASS sim no allocator imports"; fi; \
	exit $$fail

pilot: $(WORLDGEN_PILOT_TEST)
	@if [ -z "$(PILOT_CONF)" ]; then \
		echo "FAIL PILOT_CONF is required"; exit 2; \
	fi
	$(WORLDGEN_PILOT_TEST) --conf "$(PILOT_CONF)"

.PHONY: test-san
test-san: $(SRCS) tests/worldgen_driver_test.c tests/worldgen_range.c tests/worldgen_pilot.c \
		tests/terrain_dunes_test.c tests/checkpoint_test.c \
		tests/worldgen_ocean_sand_test.c tests/worldgen_dirt_wall_backgrounds_test.c \
		tests/worldgen_sand_patches_test.c tests/worldgen_terrain_runners_test.c \
		tests/worldgen_tile_rules_test.c tests/worldgen_queries_test.c \
		tests/worldgen_tunnels_test.c tests/worldgen_mount_caves_test.c \
		tests/dirt_rock_wall_runner_test.c tests/wood_tree_walls_test.c \
		tests/muds_walls_in_jungle_test.c tests/wall_frame_test.c \
		tests/place_wall_test.c \
		tests/worldgen_accept_ov_OV-PASS-092.c
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -fsanitize=address,undefined -o $(OUT)/worldgen_driver_test.asan \
		tests/worldgen_driver_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -fsanitize=undefined -o $(OUT)/worldgen_driver_test.ubsan \
		tests/worldgen_driver_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -DTR_CK_TESTING -fsanitize=address,undefined \
		-o $(OUT)/checkpoint_test.asan tests/checkpoint_test.c $(CK_SRCS) \
		src/world/world.c src/unified_random/unified_random.c src/random/random.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_ocean_sand_test.asan \
		tests/worldgen_ocean_sand_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_dirt_wall_backgrounds_test.asan \
		tests/worldgen_dirt_wall_backgrounds_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_sand_patches_test.asan \
		tests/worldgen_sand_patches_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_terrain_runners_test.asan \
		tests/worldgen_terrain_runners_test.c src/worldgen/terrain_runners.c \
		src/worldgen/worldgen_tile_rules.c src/worldgen/place_wall.c \
		src/worldgen/wall_frame.c src/worldgen/worldgen_queries.c \
		src/world/world.c src/numeric/numeric.c \
		src/rng/rng_stream.c src/unified_random/unified_random.c src/random/random.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_tile_rules_test.asan tests/worldgen_tile_rules_test.c \
		src/worldgen/worldgen_tile_rules.c
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_queries_test.asan tests/worldgen_queries_test.c \
		src/worldgen/worldgen_queries.c src/world/world.c
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_tunnels_test.asan tests/worldgen_tunnels_test.c \
		$(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_mount_caves_test.asan tests/worldgen_mount_caves_test.c \
		$(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/dirt_rock_wall_runner_test.asan \
		tests/dirt_rock_wall_runner_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/wood_tree_walls_test.asan tests/wood_tree_walls_test.c \
		$(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/muds_walls_in_jungle_test.asan \
		tests/muds_walls_in_jungle_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/wall_frame_test.asan tests/wall_frame_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/place_wall_test.asan tests/place_wall_test.c $(SRCS) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_accept_ov_OV-PASS-092.asan \
		tests/worldgen_accept_ov_OV-PASS-092.c $(SRCS) $(LDLIBS)
	$(OUT)/worldgen_driver_test.asan
	$(OUT)/worldgen_driver_test.ubsan
	$(OUT)/checkpoint_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_ocean_sand_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_dirt_wall_backgrounds_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_sand_patches_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_terrain_runners_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_tile_rules_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_queries_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_tunnels_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_mount_caves_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/dirt_rock_wall_runner_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/wood_tree_walls_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/muds_walls_in_jungle_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/wall_frame_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/place_wall_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_accept_ov_OV-PASS-092.asan
	@echo "PASS worldgen_driver sanitizers"

pilot-san: $(SRCS) tests/worldgen_pilot.c
	@if [ -z "$(PILOT_CONF)" ]; then \
		echo "FAIL PILOT_CONF is required"; exit 2; \
	fi
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -fsanitize=address,undefined -o $(OUT)/worldgen_pilot.asan \
		tests/worldgen_pilot.c $(SRCS) $(LDLIBS)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pilot.asan --conf "$(PILOT_CONF)"

accept:
	@if [ -z "$(ACCEPT_CONF)" ]; then \
		echo "FAIL ACCEPT_CONF is required"; exit 2; \
	fi
	@case "$(ACCEPT_CONF)" in \
		/*) ;; \
		*) echo "FAIL ACCEPT_CONF must be an absolute path"; exit 2;; \
	esac
	$(MAKE) -B CFLAGS="$(CFLAGS) -Werror" test
	$(WORLDGEN_ACCEPT) --conf "$(ACCEPT_CONF)"
	$(MAKE) accept-san ACCEPT_CONF="$(ACCEPT_CONF)"

accept-san: tests/worldgen_accept.c tests/worldgen_accept_lib.c $(SRCS) $(WG_SCHEMA)
	@if [ -z "$(ACCEPT_CONF)" ]; then \
		echo "FAIL ACCEPT_CONF is required"; exit 2; \
	fi
	@case "$(ACCEPT_CONF)" in \
		/*) ;; \
		*) echo "FAIL ACCEPT_CONF must be an absolute path"; exit 2;; \
	esac
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Werror -Itests -fsanitize=address,undefined \
		-o $(OUT)/worldgen_accept.asan tests/worldgen_accept.c \
		tests/worldgen_accept_lib.c $(SRCS) $(LDLIBS)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_accept.asan --conf "$(ACCEPT_CONF)"

clean:
	rm -rf $(OUT)
