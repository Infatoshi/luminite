# hellstone: playable C engine tier (parallels netherite/magma).
# CPU reference backend first; CUDA/Metal raster backends land later.
# Float discipline: -ffp-contract=off so C matches the C# oracle bit-for-bit.

CC ?= cc
AR ?= ar
CCACHE ?= $(shell command -v ccache 2>/dev/null)
COMPILE_CC := $(if $(CCACHE),$(CCACHE) )$(CC)
# Test binaries are built by one-step "$(CC) ... -o BIN tests/X.c OBJS"
# recipes. tools/cc-link.sh compiles each .c through ccache, then links
# (mold when installed), so a relink after an object change no longer
# recompiles every test source. LINK_CC=cc restores the plain driver.
LINK_CC_REAL := $(CC)
export LINK_CC_REAL
LINK_CC ?= $(CURDIR)/tools/cc-link.sh
CC := $(LINK_CC)
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
          -Wno-unused-parameter -ffp-contract=off -Iinclude -Werror $(EXTRA_CFLAGS)
OUT := ../out/csrc
ifeq ($(shell uname -s),Darwin)
CFLAGS += -Wno-unused-but-set-variable -Wno-misleading-indentation -Wno-literal-range
BREW_PREFIX := $(shell brew --prefix 2>/dev/null)
OPENSSL_PREFIX := $(shell brew --prefix openssl@3 2>/dev/null)
ifneq ($(BREW_PREFIX),)
CFLAGS += -I$(BREW_PREFIX)/include
DARWIN_LDLIBS += -L$(BREW_PREFIX)/lib
endif
ifneq ($(OPENSSL_PREFIX),)
CFLAGS += -I$(OPENSSL_PREFIX)/include
DARWIN_LDLIBS += -L$(OPENSSL_PREFIX)/lib
endif
endif
# Repo root. Oracle data lives under $(LUMINITE_ROOT)/out/cs, restored from
# cold storage (DEVLOG.md); without it the oracle-backed tests skip.
LUMINITE_ROOT ?= $(abspath $(CURDIR)/..)
LDLIBS := -lm -lcrypto -lzstd
TEST_JOBS ?= 6

CK_SRCS := sim/checkpoint/checkpoint.c
SRCS := $(wildcard sim/random/*.c sim/unified_random/*.c sim/world/*.c sim/worldgen/*.c sim/numeric/*.c sim/sim/*.c sim/rng/*.c sim/assets/*.c sim/tables/*.c sim/collision/*.c) $(CK_SRCS)
OBJ := $(OUT)/obj
SAN_OBJ := $(OUT)/obj-asan
OBJS := $(patsubst %.c,$(OBJ)/%.o,$(SRCS))
SAN_OBJS := $(patsubst %.c,$(SAN_OBJ)/%.o,$(SRCS))
FLAGS_STAMP := $(OBJ)/.flags
SAN_FLAGS_STAMP := $(SAN_OBJ)/.flags
LIB := $(OUT)/libluminite.a
SAN_LIB := $(OUT)/libluminite-asan.a
WHOLE_LIB := -Wl,--whole-archive $(LIB) -Wl,--no-whole-archive
SAN_WHOLE_LIB := -Wl,--whole-archive $(SAN_LIB) -Wl,--no-whole-archive
WG_SCHEMA := sim/worldgen/schema_bind.inc sim/worldgen/schema_writable.inc \
	       sim/worldgen/schema_unobserved_writable.inc \
	       sim/worldgen/schema_invariant.inc \
             sim/checkpoint/section_fields.inc
TOOLS := random_dump unified_random_dump world_empty_dump worldgen_pass_dump checkpoint_load worldgen_range worldgen_accept
BINS := $(addprefix $(OUT)/,$(TOOLS))
TILE_STORE_TEST := $(OUT)/tile_store_test
NUMERIC_TEST := $(OUT)/numeric_test
COLLISION_TILE_TEST := $(OUT)/collision_tile_test
COLLISION_QUERY_TEST := $(OUT)/collision_query_test
SIM_POOL_TEST := $(OUT)/sim_pool_test
CHECKPOINT_TEST := $(OUT)/checkpoint_test
GEN_SECTION_FIELDS := $(OUT)/gen_section_fields
GEN_SCHEMA_INC := $(OUT)/gen_wg_schema
WG_SCHEMA_MAP := sim/worldgen/schema_map.json
UV_PYTHON := uv run --no-project python
HARDENED_SCHEMA := $(LUMINITE_ROOT)/out/cs/schema-v2-20260827/schema-a/schema/luminite-checkpoint.schema.bin
HARDENED_PACKED := $(LUMINITE_ROOT)/out/cs/schema-v2-20260827/standard/capture-a/b000/sections
WORLDGEN_DRIVER_TEST := $(OUT)/worldgen_driver_test
TERRAIN_DUNES_TEST := $(OUT)/terrain_dunes_test
WORLDGEN_PILOT_TEST := $(OUT)/worldgen_pilot
WORLDGEN_ACCEPT := $(OUT)/worldgen_accept
WORLDGEN_ACCEPT_TEST := $(OUT)/worldgen_accept_test
WORLDGEN_OCEAN_SAND_TEST := $(OUT)/worldgen_ocean_sand_test
WORLDGEN_DIRT_WALL_BACKGROUNDS_TEST := $(OUT)/worldgen_dirt_wall_backgrounds_test
WORLDGEN_SAND_PATCHES_TEST := $(OUT)/worldgen_sand_patches_test
WORLDGEN_TERRAIN_RUNNERS_TEST := $(OUT)/worldgen_terrain_runners_test
WORLDGEN_PASSES_008_010_TEST := $(OUT)/worldgen_passes_008_010_test
WORLDGEN_PASSES_011_013_TEST := $(OUT)/worldgen_passes_011_013_test
WORLDGEN_CAVE_TUNNELS_TEST := $(OUT)/worldgen_cave_tunnels_test
WORLDGEN_PASS_014_TEST := $(OUT)/worldgen_pass_014_surface_caves_test
WORLDGEN_STATE_TEST := $(OUT)/worldgen_state_test
WORLDGEN_PASS_015_SUPPORT_TEST := $(OUT)/worldgen_pass_015_support_test
WORLDGEN_PASS_015_WAVY_TEST := $(OUT)/worldgen_pass_015_wavy_caves_test
WORLDGEN_PASS_016_TEST := $(OUT)/worldgen_pass_016_generate_ice_biome_test
WORLDGEN_PASS_017_TEST := $(OUT)/worldgen_pass_017_grass_test
WORLDGEN_PASS_018_JUNGLE_TEST := $(OUT)/worldgen_pass_018_jungle_test
WORLDGEN_SPREAD_GRASS_TEST := $(OUT)/worldgen_spread_grass_test
WORLDGEN_TILE_QUERY_TEST := $(OUT)/worldgen_tile_query
WORLDGEN_TILE_CLUMPS_TEST := $(OUT)/worldgen_tile_clumps_test
WORLDGEN_PASS_019_TEST := $(OUT)/worldgen_pass_019_mud_caves_grass_test
FAST_RANDOM_TEST := $(OUT)/fast_random_test
WORLDGEN_DESERT_WORK_TEST := $(OUT)/worldgen_desert_work_test
WORLDGEN_TILE_CORE_TEST := $(OUT)/worldgen_tile_core_test
WORLDGEN_SHAPES_TEST := $(OUT)/worldgen_shapes_test
WORLDGEN_ACTIONS_TEST := $(OUT)/worldgen_actions_test
WORLDGEN_DESERT_SURFACE_TEST := $(OUT)/worldgen_desert_surface_test
WORLDGEN_DESERT_HIVE_TEST := $(OUT)/worldgen_desert_hive_test
WORLDGEN_DESERT_BIOME_TEST := $(OUT)/worldgen_desert_biome_test
WORLDGEN_PASS_020_TEST := $(OUT)/worldgen_pass_020_full_desert_test
WORLDGEN_CHECK_3X2_TEST := $(OUT)/worldgen_check_3x2_test
WORLDGEN_PASS_020_GOLDEN_TEST := $(OUT)/worldgen_pass_020_trace_golden_test
WORLDGEN_ISLAND_STATE_TEST := $(OUT)/worldgen_island_state_test
WORLDGEN_CLOUD_ISLANDS_TEST := $(OUT)/worldgen_cloud_islands_test
WORLDGEN_PASS_021_TEST := $(OUT)/worldgen_pass_021_floating_islands_test
WORLDGEN_SHROOM_PATCH_TEST := $(OUT)/worldgen_shroom_patch_test
WORLDGEN_PASS_022_TEST := $(OUT)/worldgen_pass_022_mushroom_patches_test
WORLDGEN_PASS_023_TEST := $(OUT)/worldgen_pass_023_marble_test
WORLDGEN_GRANITE_PRESSURE_TEST := $(OUT)/worldgen_granite_pressure_test
WORLDGEN_GRANITE_BIOME_TEST := $(OUT)/worldgen_granite_biome_test
WORLDGEN_PASS_024_TEST := $(OUT)/worldgen_pass_024_granite_test
WORLDGEN_MUD_WALL_RUNNER_TEST := $(OUT)/worldgen_mud_wall_runner_test
WORLDGEN_ACCEPT_TEST_P20 := $(OUT)/worldgen_accept_test.p20.c
WORLDGEN_PASSES_025_026_TEST := $(OUT)/worldgen_passes_025_026_test
WORLDGEN_PASSES_027_028_TEST := $(OUT)/worldgen_passes_027_028_test
WORLDGEN_PASSES_033_046_TEST := $(OUT)/worldgen_passes_033_046_test
WORLDGEN_PASS_031_TEST := $(OUT)/worldgen_pass_031_lakes_test
WORLDGEN_PASS_035_TEST := $(OUT)/worldgen_pass_035_beaches_test
WORLDGEN_PASS_036_TEST := $(OUT)/worldgen_pass_036_gems_test
WORLDGEN_PASS_037_TEST := $(OUT)/worldgen_pass_037_gravitating_sand_test
WORLDGEN_PASS_034_TEST := $(OUT)/worldgen_pass_034_mountain_caves_test
WORLDGEN_PASS_038_TEST := $(OUT)/worldgen_pass_038_ocean_caves_test
WORLDGEN_PASS_039_TEST := $(OUT)/worldgen_pass_039_shimmer_test
WORLDGEN_PASS_029_TEST := $(OUT)/worldgen_pass_029_underworld_test
WORLDGEN_PASS_032_TEST := $(OUT)/worldgen_pass_032_dungeon_test
WORLDGEN_PASS_030_TEST := $(OUT)/worldgen_pass_030_corruption_test
WORLDGEN_PASS_041_TEST := $(OUT)/worldgen_pass_041_pyramids_test
WORLDGEN_PASS_043_TEST := $(OUT)/worldgen_pass_043_living_trees_test
WORLDGEN_PASS_045_TEST := $(OUT)/worldgen_pass_045_altars_test
WORLDGEN_PASS_047_TEST := $(OUT)/worldgen_pass_047_jungle_temple_test
WORLDGEN_PASS_048_TEST := $(OUT)/worldgen_pass_048_hives_test
WORLDGEN_PASS_049_TEST := $(OUT)/worldgen_pass_049_jungle_chests_test
WORLDGEN_PASS_050_TEST := $(OUT)/worldgen_pass_050_settle_liquids_test
WORLDGEN_PASS_051_TEST := $(OUT)/worldgen_pass_051_remove_water_from_sand_test
WORLDGEN_PASS_054_TEST := $(OUT)/worldgen_pass_054_smooth_world_test
WORLDGEN_PASS_055_TEST := $(OUT)/worldgen_pass_055_waterfalls_test
WORLDGEN_PASS_056_TEST := $(OUT)/worldgen_pass_056_ice_test
WORLDGEN_PASS_060_TEST := $(OUT)/worldgen_pass_060_buried_chests_test
WORLDGEN_PASS_052_TEST := $(OUT)/worldgen_pass_052_oasis_test
WORLDGEN_PASS_053_TEST := $(OUT)/worldgen_pass_053_shell_piles_test
WORLDGEN_PASS_061_TEST := $(OUT)/worldgen_pass_061_surface_chests_test
WORLDGEN_PASS_062_TEST := $(OUT)/worldgen_pass_062_jungle_chests_placement_test
WORLDGEN_PASS_063_TEST := $(OUT)/worldgen_pass_063_water_chests_test
WORLDGEN_PASS_064_TEST := $(OUT)/worldgen_pass_064_spider_caves_test
WORLDGEN_PASS_066_TEST := $(OUT)/worldgen_pass_066_moss_test
WORLDGEN_PASS_068_TEST := $(OUT)/worldgen_pass_068_cave_walls_test
WORLDGEN_PASS_070_TEST := $(OUT)/worldgen_pass_070_floating_island_houses_test
WORLDGEN_PASS_071_TEST := $(OUT)/worldgen_pass_071_quick_cleanup_test
WORLDGEN_PASS_072_TEST := $(OUT)/worldgen_pass_072_pots_test
WORLDGEN_PASS_073_TEST := $(OUT)/worldgen_pass_073_hellforge_test
WORLDGEN_PASS_074_TEST := $(OUT)/worldgen_pass_074_spreading_grass_test
WORLDGEN_PASS_075_TEST := $(OUT)/worldgen_pass_075_surface_ore_and_stone_test
WORLDGEN_PASS_076_TEST := $(OUT)/worldgen_pass_076_place_fallen_log_test
WORLDGEN_PASS_077_TEST := $(OUT)/worldgen_pass_077_traps_test
WORLDGEN_PASS_078_TEST := $(OUT)/worldgen_pass_078_piles_test
WORLDGEN_PASS_079_TEST := $(OUT)/worldgen_pass_079_spawn_point_test
WORLDGEN_PASS_080_TEST := $(OUT)/worldgen_pass_080_grass_wall_test
WORLDGEN_PASS_081_TEST := $(OUT)/worldgen_pass_081_guide_test
WORLDGEN_PASS_082_TEST := $(OUT)/worldgen_pass_082_sunflowers_test
WORLDGEN_PASS_083_TEST := $(OUT)/worldgen_pass_083_planting_trees_test
WORLDGEN_PASS_084_TEST := $(OUT)/worldgen_pass_084_herbs_test
WORLDGEN_PASS_085_TEST := $(OUT)/worldgen_pass_085_dye_plants_test
WORLDGEN_PASS_086_TEST := $(OUT)/worldgen_pass_086_webs_and_honey_test
WORLDGEN_PASS_087_TEST := $(OUT)/worldgen_pass_087_weeds_test
WORLDGEN_PASS_088_TEST := $(OUT)/worldgen_pass_088_glowing_mushrooms_test
WORLDGEN_PASS_089_TEST := $(OUT)/worldgen_pass_089_jungle_plants_test
WORLDGEN_PASS_090_TEST := $(OUT)/worldgen_pass_090_vines_test
WORLDGEN_PASS_091_TEST := $(OUT)/worldgen_pass_091_flowers_test
WORLDGEN_PASS_093_TEST := $(OUT)/worldgen_pass_093_gems_in_ice_biome_test
WORLDGEN_PASS_094_TEST := $(OUT)/worldgen_pass_094_random_gems_test
WORLDGEN_PASS_095_TEST := $(OUT)/worldgen_pass_095_moss_grass_test
WORLDGEN_PASS_097_TEST := $(OUT)/worldgen_pass_097_larva_test
WORLDGEN_PASS_098_TEST := $(OUT)/worldgen_pass_098_settle_liquids_again_test
WORLDGEN_PASS_099_TEST := $(OUT)/worldgen_pass_099_cactus_palm_coral_test
WORLDGEN_PASS_100_TEST := $(OUT)/worldgen_pass_100_tile_cleanup_test
WORLDGEN_PASS_101_TEST := $(OUT)/worldgen_pass_101_lihzahrd_altars_test
WORLDGEN_PASS_102_TEST := $(OUT)/worldgen_pass_102_micro_biomes_test
WORLDGEN_PASS_103_TEST := $(OUT)/worldgen_pass_103_water_plants_test
WORLDGEN_PASS_104_TEST := $(OUT)/worldgen_pass_104_stalac_test
WORLDGEN_PASS_105_TEST := $(OUT)/worldgen_pass_105_remove_broken_traps_test
WORLDGEN_PASS_106_TEST := $(OUT)/worldgen_pass_106_final_cleanup_test
WORLDGEN_PASS_057_TEST := $(OUT)/worldgen_pass_057_wall_variety_test
WORLDGEN_PASS_058_TEST := $(OUT)/worldgen_pass_058_life_crystals_test
WORLDGEN_PASS_059_TEST := $(OUT)/worldgen_pass_059_statues_test
WORLDGEN_PASS_065_TEST := $(OUT)/worldgen_pass_065_gem_caves_test
WORLDGEN_PASS_067_TEST := $(OUT)/worldgen_pass_067_temple_test
WORLDGEN_PASS_069_TEST := $(OUT)/worldgen_pass_069_jungle_trees_test
WORLDGEN_AUDIT_REGISTERED_TEST := $(OUT)/worldgen_audit_registered_test
WORLDGEN_GROW_TREE_TEST := $(OUT)/worldgen_grow_tree_test
WORLDGEN_CHASM_RUNNER_TEST := $(OUT)/worldgen_chasm_runner_test
WORLDGEN_PLACE_3X2_TEST := $(OUT)/worldgen_place_3x2_test
WORLDGEN_CRIM_BIOME_TEST := $(OUT)/worldgen_crim_biome_test
WORLDGEN_DUNGEON_GEOMETRY_TEST := $(OUT)/worldgen_dungeon_geometry_test
WORLDGEN_BURIED_CHEST_TEST := $(OUT)/worldgen_buried_chest_test
WORLDGEN_DUNGEON_FURNITURE_TEST := $(OUT)/worldgen_dungeon_furniture_test
UNIFIED_RANDOM_LARGE_RANGE_TEST := $(OUT)/unified_random_large_range_test
WORLDGEN_TILE_RULES_TEST := $(OUT)/worldgen_tile_rules_test
WORLDGEN_QUERIES_TEST := $(OUT)/worldgen_queries_test
WORLDGEN_TUNNELS_TEST := $(OUT)/worldgen_tunnels_test
WORLDGEN_MOUNT_CAVES_TEST := $(OUT)/worldgen_mount_caves_test
DIRT_ROCK_WALL_RUNNER_TEST := $(OUT)/dirt_rock_wall_runner_test
WOOD_TREE_WALLS_TEST := $(OUT)/wood_tree_walls_test
MUDS_WALLS_IN_JUNGLE_TEST := $(OUT)/muds_walls_in_jungle_test
WALL_FRAME_TEST := $(OUT)/wall_frame_test
PLACE_WALL_TEST := $(OUT)/place_wall_test
TILE_QUERY_FUZZ_TEST := $(OUT)/tile_query_fuzz_test
WORLDGEN_MUSHROOMS_TEST := $(OUT)/worldgen_accept_ov_OV-PASS-092
SIM_OBJECT := $(OUT)/sim.o
SAN_CFLAGS := -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
              -Wno-unused-parameter -ffp-contract=off -Iinclude -fno-omit-frame-pointer \
              -Werror -fsanitize=address,undefined
include assets.mk
include fuzz.mk
# C tests and tick gate confs name oracle data from LUMINITE_ROOT (top).
CFLAGS +=-DLUMINITE_ROOT='"$(LUMINITE_ROOT)"'
SAN_CFLAGS += -DLUMINITE_ROOT='"$(LUMINITE_ROOT)"'
-include tick.mk
include nn.mk
# C table generators (defined before tables/*.mk so prerequisites expand).
GENFLAT := $(OUT)/genflat
TILE_SETS_DUMP := $(LUMINITE_ROOT)/out/cs/tables/dump_world/tile_sets.jsonl
GEN_NPC_HELPER := $(OUT)/gen_npc_helper
GEN_PLAYER_HELPER := $(OUT)/gen_player_helper
GEN_SMALL_TABLES := $(OUT)/gen_small_tables
GENTABLE := $(OUT)/gentable
GEN_TBP := $(OUT)/gen_tod_buff_prefix
GEN_WORLD_TABLES := $(OUT)/gen_world_tables
GEN_PROJ_ITEM := $(OUT)/gen_proj_item
GEN_SHOPS_NPC := $(OUT)/gen_shops_npc
GEN_LIGHT := $(OUT)/gen_light

TABLE_CHECKS :=
ifneq ($(wildcard $(LUMINITE_ROOT)/out/cs/tables),)
include $(wildcard tables/*.mk)
endif

.PHONY: tables-check
tables-check: $(TABLE_CHECKS)

$(GENFLAT): tools/genflat.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -o $@ $< -lcrypto $(DARWIN_LDLIBS)

gen-flat: $(GENFLAT)
	$(GENFLAT) tile-solid --dump $(TILE_SETS_DUMP) --out-dir sim/collision
	$(GENFLAT) collision-tile-tables --dump $(TILE_SETS_DUMP) --out sim/collision/collision_tile_tables.inc
	$(GENFLAT) tile-query-fuzz --dump $(TILE_SETS_DUMP) --out sim/worldgen/tile_query_fuzz_platforms.inc

.PHONY: gen-flat

$(GEN_NPC_HELPER): tools/gen_npc_helper.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(CFLAGS) -o $@ $< $(LDLIBS)

$(GEN_PLAYER_HELPER): tools/gen_player_helper.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(CFLAGS) -o $@ $< $(LDLIBS)

$(GEN_SMALL_TABLES): tools/gen_small_tables.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -o $@ $<

$(GENTABLE): tools/gentable.c tools/jdom.h
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -Itools $(filter -I%,$(CFLAGS)) -o $@ tools/gentable.c -lcrypto $(DARWIN_LDLIBS)

$(GEN_TBP): tools/gen_tod_buff_prefix.c tools/tg_util.h tools/jdom.h
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -Itools $(filter -I%,$(CFLAGS)) -o $@ tools/gen_tod_buff_prefix.c -lcrypto $(DARWIN_LDLIBS)

$(GEN_WORLD_TABLES): tools/gen_world_tables.c tools/tg_util.h tools/jdom.h
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -Itools $(filter -I%,$(CFLAGS)) -o $@ tools/gen_world_tables.c -lcrypto $(DARWIN_LDLIBS)

$(GEN_PROJ_ITEM): tools/gen_proj_item.c tools/tg_util.h tools/jdom.h
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -Itools $(filter -I%,$(CFLAGS)) -o $@ tools/gen_proj_item.c -lcrypto $(DARWIN_LDLIBS)

$(GEN_SHOPS_NPC): tools/gen_shops_npc.c tools/tg_util.h tools/jdom.h
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -Itools $(filter -I%,$(CFLAGS)) -o $@ tools/gen_shops_npc.c -lcrypto $(DARWIN_LDLIBS)

$(GEN_LIGHT): tools/gen_light.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -o $@ tools/gen_light.c

$(GEN_SCHEMA_INC): tools/gen_wg_schema.c tools/tg_util.h tools/jdom.h
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -Itools $(filter -I%,$(CFLAGS)) -o $@ tools/gen_wg_schema.c -lcrypto $(DARWIN_LDLIBS)

$(TICK_GEN): tools/gen_tick_schema.c tools/tg_util.h tools/jdom.h
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -Itools $(filter -I%,$(CFLAGS)) -o $@ tools/gen_tick_schema.c -lcrypto $(DARWIN_LDLIBS)

$(TICK_SIM_GEN): tools/gen_tick_sim.c tools/tg_util.h tools/jdom.h
	@mkdir -p $(dir $@)
	$(COMPILE_CC) -std=c11 -O2 -Wall -Wextra -Werror -Itools $(filter -I%,$(CFLAGS)) -o $@ tools/gen_tick_sim.c -lcrypto $(DARWIN_LDLIBS)

gen-equiv: $(GENFLAT) $(GEN_NPC_HELPER) $(GEN_PLAYER_HELPER) $(GEN_SMALL_TABLES) $(GENTABLE) $(GEN_TBP) $(GEN_WORLD_TABLES) $(GEN_PROJ_ITEM) $(GEN_SHOPS_NPC) $(GEN_LIGHT) $(GEN_SCHEMA_INC) $(TICK_GEN) $(TICK_SIM_GEN)
	bash tests/gen_equiv.sh $(OUT)

.PHONY: gen-equiv

.PHONY: all test-build test schema-inc schema-wg schema-wg-check pilot pilot-san test-san \
	accept-fast accept-inspect accept-exact accept accept-san clean FORCE

FORCE:

$(FLAGS_STAMP): FORCE
	@mkdir -p $(dir $@)
	@flags='$(COMPILE_CC) $(CFLAGS)'; \
		test -r $@ && test "$$(cat $@)" = "$$flags" || printf '%s\n' "$$flags" > $@

$(SAN_FLAGS_STAMP): FORCE
	@mkdir -p $(dir $@)
	@flags='$(COMPILE_CC) $(SAN_CFLAGS)'; \
		test -r $@ && test "$$(cat $@)" = "$$flags" || printf '%s\n' "$$flags" > $@

$(OBJS): $(FLAGS_STAMP)
$(SAN_OBJS): $(SAN_FLAGS_STAMP)

$(OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(CFLAGS) -MMD -MP -c -o $@ $<

$(SAN_OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(SAN_CFLAGS) -MMD -MP -c -o $@ $<

# Generated table bit helpers trip -Wsign-conversion under SAN_CFLAGS.
# Keep SAN_LIB buildable so accept-san can instrument worldgen.
$(SAN_OBJ)/sim/tables/%.o: sim/tables/%.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -MMD -MP -c -o $@ $<

$(LIB): $(OBJS) Makefile
	@mkdir -p $(dir $@)
	$(AR) rcs $@ $(OBJS)

$(SAN_LIB): $(SAN_OBJS) Makefile
	@mkdir -p $(dir $@)
	$(AR) rcs $@ $(SAN_OBJS)

-include $(OBJS:.o=.d) $(SAN_OBJS:.o=.d)

# all runs the schema-wg check only when one of its inputs changed: the
# check is a pure function of the generator, the map, the hardened schema,
# the packed sections and the committed .inc files. `make schema-wg-check`
# still forces it.
SCHEMA_WG_STAMP := $(OUT)/stamps/schema-wg-check.ok
$(SCHEMA_WG_STAMP): $(wildcard sim/worldgen/*.py) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) \
		$(wildcard $(HARDENED_PACKED)/*) $(WG_SCHEMA)
	@$(MAKE) --no-print-directory schema-wg-check
	@mkdir -p $(@D) && touch $@

all: $(SCHEMA_WG_STAMP) $(BINS)

$(OUT)/%: tests/%.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $< $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASS_059_TEST): tests/worldgen_pass_059_statues_test.c tests/worldgen_accept_lib.c \
		tests/worldgen_accept.h $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Itests -o $@ tests/worldgen_pass_059_statues_test.c \
		tests/worldgen_accept_lib.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASS_057_TEST): tests/worldgen_pass_057_wall_variety_test.c tests/worldgen_accept_lib.c \
		tests/worldgen_accept.h $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Itests -o $@ tests/worldgen_pass_057_wall_variety_test.c \
		tests/worldgen_accept_lib.c $(WHOLE_LIB) $(LDLIBS)

$(TILE_STORE_TEST): tests/tile_store_test.c sim/world/world.c include/terraria/world.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/tile_store_test.c sim/world/world.c

$(NUMERIC_TEST): tests/numeric_test.c sim/numeric/numeric.c include/terraria/numeric.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/numeric_test.c sim/numeric/numeric.c $(LDLIBS)

$(COLLISION_TILE_TEST): tests/collision_tile_test.c sim/collision/collision_tile.c \
		sim/collision/collision_tile_tables.inc sim/world/world.c \
		sim/worldgen/tile_query.c sim/numeric/numeric.c \
		include/terraria/collision_tile.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/collision_tile_test.c sim/collision/collision_tile.c \
		sim/world/world.c sim/worldgen/tile_query.c sim/numeric/numeric.c $(LDLIBS)

$(SIM_OBJECT): sim/sim/sim.c include/terraria/sim.h include/terraria/unified_random.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -c -o $@ sim/sim/sim.c

$(SIM_POOL_TEST): tests/sim_pool_test.c $(SIM_OBJECT) sim/unified_random/unified_random.c sim/random/random.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/sim_pool_test.c $(SIM_OBJECT) \
		sim/unified_random/unified_random.c sim/random/random.c $(LDLIBS)

$(OUT)/checkpoint_load: tests/checkpoint_load.c $(CK_SRCS) sim/world/world.c \
		sim/unified_random/unified_random.c sim/random/random.c \
		include/terraria/checkpoint.h include/terraria/world.h \
		sim/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/checkpoint_load.c $(CK_SRCS) sim/world/world.c \
		sim/unified_random/unified_random.c sim/random/random.c $(LDLIBS)

$(CHECKPOINT_TEST): tests/checkpoint_test.c $(CK_SRCS) sim/world/world.c \
		sim/unified_random/unified_random.c sim/random/random.c \
		include/terraria/checkpoint.h include/terraria/world.h \
		sim/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DTR_CK_TESTING -o $@ tests/checkpoint_test.c $(CK_SRCS) sim/world/world.c \
		sim/unified_random/unified_random.c sim/random/random.c $(LDLIBS)

$(GEN_SECTION_FIELDS): sim/checkpoint/gen_section_fields.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ sim/checkpoint/gen_section_fields.c

schema-inc: $(GEN_SECTION_FIELDS)
	$(GEN_SECTION_FIELDS) $(HARDENED_SCHEMA) $(HARDENED_PACKED) sim/checkpoint/section_fields.inc

# schema_*.inc are generated from schema_map.json. Never hand-edit them.
schema-wg: $(GEN_SCHEMA_INC)
	@mkdir -p $(OUT)/schema-wg-a $(OUT)/schema-wg-b
	$(GEN_SCHEMA_INC) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(OUT)/schema-wg-a $(HARDENED_PACKED)
	$(GEN_SCHEMA_INC) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(OUT)/schema-wg-b $(HARDENED_PACKED)
	@for f in schema_bind.inc schema_writable.inc schema_unobserved_writable.inc schema_invariant.inc; do \
		cmp -s $(OUT)/schema-wg-a/$$f $(OUT)/schema-wg-b/$$f || { echo "FAIL schema-wg $$f not byte-identical"; exit 1; }; \
		cp $(OUT)/schema-wg-a/$$f sim/worldgen/$$f; \
	done
	$(GEN_SCHEMA_INC) selftest $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(HARDENED_PACKED)
	@echo "PASS schema-wg byte-identical regenerate"

schema-wg-check: $(GEN_SCHEMA_INC)
	@mkdir -p $(OUT)/schema-wg-check-a $(OUT)/schema-wg-check-b
	$(GEN_SCHEMA_INC) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(OUT)/schema-wg-check-a $(HARDENED_PACKED)
	$(GEN_SCHEMA_INC) $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(OUT)/schema-wg-check-b $(HARDENED_PACKED)
	@for f in schema_bind.inc schema_writable.inc schema_unobserved_writable.inc schema_invariant.inc; do \
		cmp -s $(OUT)/schema-wg-check-a/$$f $(OUT)/schema-wg-check-b/$$f || { echo "FAIL schema-wg-check $$f not byte-identical"; exit 1; }; \
		cmp -s $(OUT)/schema-wg-check-a/$$f sim/worldgen/$$f || { echo "FAIL schema-wg-check stale sim/worldgen/$$f; run make schema-wg"; exit 1; }; \
	done
	$(GEN_SCHEMA_INC) selftest $(WG_SCHEMA_MAP) $(HARDENED_SCHEMA) $(HARDENED_PACKED)
	@echo "PASS schema-wg-check generated files current"

$(WORLDGEN_DRIVER_TEST): tests/worldgen_driver_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_driver_test.c $(WHOLE_LIB) $(LDLIBS)

$(TERRAIN_DUNES_TEST): tests/terrain_dunes_test.c \
		sim/worldgen/terrain_pass.c sim/worldgen/dunes_pass.c \
		sim/rng/rng_stream.c sim/world/world.c sim/numeric/numeric.c \
		sim/unified_random/unified_random.c sim/random/random.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/terrain_dunes_test.c \
		sim/worldgen/terrain_pass.c sim/worldgen/dunes_pass.c \
		sim/rng/rng_stream.c sim/world/world.c sim/numeric/numeric.c \
		sim/unified_random/unified_random.c sim/random/random.c $(LDLIBS)

$(WORLDGEN_PILOT_TEST): tests/worldgen_pilot.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pilot.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_ACCEPT): tests/worldgen_accept.c tests/worldgen_accept_lib.c \
		tests/worldgen_accept.h $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Itests -o $@ tests/worldgen_accept.c \
		tests/worldgen_accept_lib.c $(WHOLE_LIB) $(LDLIBS)

$(OUT)/worldgen_accept.asan: tests/worldgen_accept.c tests/worldgen_accept_lib.c \
		tests/worldgen_accept.h $(SAN_LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Werror -Itests -fsanitize=address,undefined \
		-o $@ tests/worldgen_accept.c \
		tests/worldgen_accept_lib.c $(SAN_WHOLE_LIB) $(LDLIBS)

# Passes 0-106 are supported. Probe out-of-range pass 107 as unsupported.
# The committed accept unit test still names prefix [0,18) and pass 19.
# Compile a patched variant; do not edit that test source.
$(WORLDGEN_ACCEPT_TEST_P20): tests/worldgen_accept_test.c Makefile
	@mkdir -p $(OUT)
	$(UV_PYTHON) -B -c "from pathlib import Path; s=Path('tests/worldgen_accept_test.c').read_text(); s=s.replace('PASS prefix [0,18)', 'PASS prefix [0,42)', 1); s=s.replace('pass.id\", \"19\"', 'pass.id\", \"107\"', 1); s=s.replace('    CHECK(tr_wg_accept_set_key(&config, \"pass.id\", \"107\", 0, err) == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_0\", k_b0, 0, err)\n          == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_3\", k_b3, 0, err)\n          == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_4\", k_b3, 0, err)\n          == TR_WG_ACCEPT_OK);\n    rc = tr_wg_accept_validate(&config, err);\n    fclose(err);\n    CHECK(rc == TR_WG_ACCEPT_CONFIG);\n    CHECK(contains(buf, \"unsupported pass\"));', '    rc = tr_wg_accept_set_key(&config, \"pass.id\", \"107\", 0, err);\n    CHECK(rc == TR_WG_ACCEPT_CONFIG);\n    fclose(err);\n    CHECK(contains(buf, \"unsupported pass\"));\n    (void)k_b3;', 1); s=s.replace('    CHECK(contains(outbuf, \"PASS prefix [0,42)\"));\n    CHECK(!contains(outbuf, \"prefix [0,42)\"));\n    CHECK(!contains(outbuf, \"prefix [0,43)\"));', '    CHECK(contains(outbuf, \"PASS prefix [0,42)\"));\n    CHECK(contains(outbuf, \"PASS prefix [0,43)\"));', 1); s=s.replace('    CHECK(tr_wg_accept_set_key(&config, \"pass.id\", \"42\", 0, err) == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_0\", k_b0, 0, err)\n          == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_42\", k_b42, 0, err)\n          == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_43\", k_b43, 0, err)\n          == TR_WG_ACCEPT_OK);', '    CHECK(tr_wg_accept_set_key(&config, \"pass.id\", \"47\", 0, err) == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_0\", k_b0, 0, err)\n          == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_42\", k_b42, 0, err)\n          == TR_WG_ACCEPT_OK);\n    CHECK(tr_wg_accept_set_key(&config, \"fixture.boundary_43\", k_b43, 0, err)\n          == TR_WG_ACCEPT_OK);', 1); needle='        '+chr(34)+'fixture.boundary_18 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b018'+chr(92)+'n'+chr(34)+chr(10); insert=needle+'        '+chr(34)+'fixture.boundary_19 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b019'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_20 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b020'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_21 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b021'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_22 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b022'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_23 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b023'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_24 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b024'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_25 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b025'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_26 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b026'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_27 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b027'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_28 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b028'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_29 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b029'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_30 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b030'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_31 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b031'+chr(92)+'n'+chr(34)+chr(10)+'        '+chr(34)+'fixture.boundary_32 = '+chr(34)+' LUMINITE_ROOT '+chr(34)+'/out/cs/schema-v2-20260827/standard/capture-a/b032'+chr(92)+'n'+chr(34)+chr(10); assert needle in s, 'FAIL accept-test prefix-42 patch'; Path('$(WORLDGEN_ACCEPT_TEST_P20)').write_text(s.replace(needle, insert, 1))"

$(WORLDGEN_ACCEPT_TEST): $(WORLDGEN_ACCEPT_TEST_P20) tests/worldgen_accept_lib.c \
		tests/worldgen_accept.h $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Itests -o $@ $(WORLDGEN_ACCEPT_TEST_P20) \
		tests/worldgen_accept_lib.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_SAND_PATCHES_TEST): tests/worldgen_sand_patches_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_sand_patches_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_TILE_RULES_TEST): tests/worldgen_tile_rules_test.c sim/worldgen/worldgen_tile_rules.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_tile_rules_test.c sim/worldgen/worldgen_tile_rules.c

$(WORLDGEN_QUERIES_TEST): tests/worldgen_queries_test.c sim/worldgen/worldgen_queries.c sim/world/world.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_queries_test.c sim/worldgen/worldgen_queries.c sim/world/world.c

$(WORLDGEN_TERRAIN_RUNNERS_TEST): tests/worldgen_terrain_runners_test.c \
		sim/worldgen/terrain_runners.c sim/worldgen/worldgen_tile_rules.c \
		sim/worldgen/place_wall.c sim/worldgen/wall_frame.c \
		sim/worldgen/worldgen_queries.c \
		sim/world/world.c sim/numeric/numeric.c sim/rng/rng_stream.c \
		sim/unified_random/unified_random.c sim/random/random.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_terrain_runners_test.c \
		sim/worldgen/terrain_runners.c sim/worldgen/worldgen_tile_rules.c \
		sim/worldgen/place_wall.c sim/worldgen/wall_frame.c \
		sim/worldgen/worldgen_queries.c \
		sim/world/world.c sim/numeric/numeric.c sim/rng/rng_stream.c \
		sim/unified_random/unified_random.c sim/random/random.c $(LDLIBS)

$(WORLDGEN_TUNNELS_TEST): tests/worldgen_tunnels_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_tunnels_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_MOUNT_CAVES_TEST): tests/worldgen_mount_caves_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_mount_caves_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_CAVE_TUNNELS_TEST): tests/worldgen_cave_tunnels_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_cave_tunnels_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASS_014_TEST): tests/worldgen_pass_014_surface_caves_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pass_014_surface_caves_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_STATE_TEST): tests/worldgen_state_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_state_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASS_015_SUPPORT_TEST): tests/worldgen_pass_015_support_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pass_015_support_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASS_015_WAVY_TEST): tests/worldgen_pass_015_wavy_caves_test.c \
		sim/worldgen/pass_015_wavy_caves.c sim/random/random.c \
		sim/unified_random/unified_random.c sim/world/world.c \
		sim/numeric/numeric.c sim/rng/rng_stream.c \
		include/terraria/worldgen_pass_015_wavy_caves.h \
		include/terraria/worldgen_pass_015_support.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pass_015_wavy_caves_test.c \
		sim/worldgen/pass_015_wavy_caves.c sim/random/random.c \
		sim/unified_random/unified_random.c sim/world/world.c \
		sim/numeric/numeric.c sim/rng/rng_stream.c $(LDLIBS)

$(WORLDGEN_PASS_016_TEST): tests/worldgen_pass_016_generate_ice_biome_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pass_016_generate_ice_biome_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASS_017_TEST): tests/worldgen_pass_017_grass_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pass_017_grass_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASS_018_JUNGLE_TEST): tests/worldgen_pass_018_jungle_test.c \
		sim/worldgen/pass_018_jungle.c sim/random/random.c \
		sim/unified_random/unified_random.c sim/world/world.c \
		sim/numeric/numeric.c sim/rng/rng_stream.c \
		include/terraria/worldgen_pass_018_jungle.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pass_018_jungle_test.c \
		sim/worldgen/pass_018_jungle.c sim/random/random.c \
		sim/unified_random/unified_random.c sim/world/world.c \
		sim/numeric/numeric.c sim/rng/rng_stream.c $(LDLIBS)

$(WORLDGEN_SPREAD_GRASS_TEST): tests/worldgen_spread_grass_test.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c include/terraria/worldgen_spread_grass.h \
		include/terraria/tile_query.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_spread_grass_test.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c $(LDLIBS)

$(WORLDGEN_TILE_QUERY_TEST): tests/worldgen_tile_query.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c include/terraria/tile_query.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_tile_query.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c $(LDLIBS)

$(WORLDGEN_TILE_CLUMPS_TEST): tests/worldgen_tile_clumps_test.c \
		sim/worldgen/pass_019_mud_caves_grass.c sim/worldgen/tile_clumps.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c include/terraria/worldgen_tile_clumps.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_tile_clumps_test.c \
		sim/worldgen/pass_019_mud_caves_grass.c sim/worldgen/tile_clumps.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c $(LDLIBS)

$(WORLDGEN_PASS_019_TEST): tests/worldgen_pass_019_mud_caves_grass_test.c \
		sim/worldgen/pass_019_mud_caves_grass.c sim/worldgen/tile_clumps.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c \
		include/terraria/worldgen_pass_019_mud_caves_grass.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_pass_019_mud_caves_grass_test.c \
		sim/worldgen/pass_019_mud_caves_grass.c sim/worldgen/tile_clumps.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c $(LDLIBS)

$(WORLDGEN_MUD_WALL_RUNNER_TEST): tests/worldgen_mud_wall_runner_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_mud_wall_runner_test.c $(WHOLE_LIB) $(LDLIBS)

$(UNIFIED_RANDOM_LARGE_RANGE_TEST): tests/unified_random_large_range_test.c \
		sim/random/random.c sim/unified_random/unified_random.c sim/rng/rng_stream.c \
		include/terraria/random.h include/terraria/unified_random.h \
		include/terraria/rng_stream.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/unified_random_large_range_test.c \
		sim/random/random.c sim/unified_random/unified_random.c \
		sim/rng/rng_stream.c $(LDLIBS)

$(WORLDGEN_PASSES_025_026_TEST): tests/worldgen_passes_025_026_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_passes_025_026_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASSES_027_028_TEST): tests/worldgen_passes_027_028_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_passes_027_028_test.c $(WHOLE_LIB) $(LDLIBS)

$(WORLDGEN_PASSES_033_046_TEST): tests/worldgen_passes_033_046_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/worldgen_passes_033_046_test.c $(WHOLE_LIB) $(LDLIBS)

$(DIRT_ROCK_WALL_RUNNER_TEST): tests/dirt_rock_wall_runner_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/dirt_rock_wall_runner_test.c $(WHOLE_LIB) $(LDLIBS)

$(WOOD_TREE_WALLS_TEST): tests/wood_tree_walls_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/wood_tree_walls_test.c $(WHOLE_LIB) $(LDLIBS)

$(MUDS_WALLS_IN_JUNGLE_TEST): tests/muds_walls_in_jungle_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/muds_walls_in_jungle_test.c $(WHOLE_LIB) $(LDLIBS)

$(PLACE_WALL_TEST): tests/place_wall_test.c $(LIB) $(WG_SCHEMA)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/place_wall_test.c $(WHOLE_LIB) $(LDLIBS)

$(COLLISION_QUERY_TEST): tests/collision_query_test.c $(LIB)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/collision_query_test.c $(WHOLE_LIB) $(LDLIBS)

$(TILE_QUERY_FUZZ_TEST): tests/tile_query_fuzz_test.c $(LIB)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/tile_query_fuzz_test.c $(WHOLE_LIB) $(LDLIBS)

# Pinned oracle-verified goldens (early DEVLOG seed entry in git history, from the
# terraria.c archive three-way parity runs: raw headless oracle == C == runner).
# rc=0 pass, rc=1 real divergence. A hash that changed without an oracle
# re-derivation is a bug until proven otherwise.
test-build: all $(TILE_STORE_TEST) $(NUMERIC_TEST) $(COLLISION_TILE_TEST) $(COLLISION_QUERY_TEST) $(SIM_POOL_TEST) $(CHECKPOINT_TEST) \
		$(WORLDGEN_DRIVER_TEST) $(TERRAIN_DUNES_TEST) $(WORLDGEN_ACCEPT_TEST) \
		$(WORLDGEN_OCEAN_SAND_TEST) $(WORLDGEN_DIRT_WALL_BACKGROUNDS_TEST) \
		$(WORLDGEN_SAND_PATCHES_TEST) $(WORLDGEN_TERRAIN_RUNNERS_TEST) \
		$(WORLDGEN_PASSES_008_010_TEST) $(WORLDGEN_PASSES_011_013_TEST) \
		$(WORLDGEN_CAVE_TUNNELS_TEST) $(WORLDGEN_PASS_014_TEST) \
		$(WORLDGEN_STATE_TEST) $(WORLDGEN_PASS_015_SUPPORT_TEST) \
		$(WORLDGEN_PASS_015_WAVY_TEST) \
		$(WORLDGEN_PASS_016_TEST) $(WORLDGEN_PASS_017_TEST) \
		$(WORLDGEN_PASS_018_JUNGLE_TEST) $(WORLDGEN_MUD_WALL_RUNNER_TEST) \
		$(WORLDGEN_SPREAD_GRASS_TEST) $(WORLDGEN_TILE_QUERY_TEST) \
		$(WORLDGEN_TILE_CLUMPS_TEST) $(WORLDGEN_PASS_019_TEST) \
		$(FAST_RANDOM_TEST) $(WORLDGEN_DESERT_WORK_TEST) \
		$(WORLDGEN_TILE_CORE_TEST) $(WORLDGEN_SHAPES_TEST) \
		$(WORLDGEN_ACTIONS_TEST) $(WORLDGEN_DESERT_SURFACE_TEST) \
		$(WORLDGEN_DESERT_HIVE_TEST) $(WORLDGEN_DESERT_BIOME_TEST) \
		$(WORLDGEN_PASS_020_TEST) $(WORLDGEN_CHECK_3X2_TEST) \
		$(WORLDGEN_PASS_020_GOLDEN_TEST) \
		$(WORLDGEN_ISLAND_STATE_TEST) $(WORLDGEN_CLOUD_ISLANDS_TEST) \
		$(WORLDGEN_PASS_021_TEST) \
		$(WORLDGEN_SHROOM_PATCH_TEST) $(WORLDGEN_PASS_022_TEST) \
		$(WORLDGEN_PASS_023_TEST) \
		$(WORLDGEN_GRANITE_PRESSURE_TEST) $(WORLDGEN_GRANITE_BIOME_TEST) \
		$(WORLDGEN_PASS_024_TEST) \
		$(UNIFIED_RANDOM_LARGE_RANGE_TEST) \
		$(WORLDGEN_PASSES_025_026_TEST) $(WORLDGEN_PASSES_027_028_TEST) \
		$(WORLDGEN_PASS_031_TEST) \
		$(WORLDGEN_PASSES_033_046_TEST) \
		$(WORLDGEN_PASS_035_TEST) $(WORLDGEN_PASS_036_TEST) \
		$(WORLDGEN_PASS_037_TEST) \
		$(WORLDGEN_PASS_034_TEST) $(WORLDGEN_PASS_038_TEST) \
		$(WORLDGEN_PASS_039_TEST) $(WORLDGEN_PASS_029_TEST) $(WORLDGEN_PASS_032_TEST) $(WORLDGEN_PASS_030_TEST) \
		$(WORLDGEN_PASS_041_TEST) $(WORLDGEN_PASS_043_TEST) $(WORLDGEN_PASS_045_TEST) \
		$(WORLDGEN_PASS_047_TEST) $(WORLDGEN_PASS_048_TEST) $(WORLDGEN_PASS_049_TEST) \
		$(WORLDGEN_PASS_050_TEST) $(WORLDGEN_PASS_051_TEST) $(WORLDGEN_PASS_054_TEST) $(WORLDGEN_PASS_055_TEST) \
		$(WORLDGEN_PASS_056_TEST) $(WORLDGEN_PASS_057_TEST) $(WORLDGEN_PASS_058_TEST) \
		$(WORLDGEN_PASS_059_TEST) $(WORLDGEN_PASS_060_TEST) \
		$(WORLDGEN_PASS_052_TEST) $(WORLDGEN_PASS_053_TEST) $(WORLDGEN_PASS_061_TEST) $(WORLDGEN_PASS_062_TEST) $(WORLDGEN_PASS_063_TEST) $(WORLDGEN_PASS_064_TEST) \
		$(WORLDGEN_PASS_065_TEST) $(WORLDGEN_PASS_066_TEST) $(WORLDGEN_PASS_067_TEST) $(WORLDGEN_PASS_068_TEST) $(WORLDGEN_PASS_069_TEST) $(WORLDGEN_PASS_070_TEST) $(WORLDGEN_PASS_071_TEST) $(WORLDGEN_PASS_072_TEST) $(WORLDGEN_PASS_073_TEST) $(WORLDGEN_PASS_074_TEST) $(WORLDGEN_PASS_075_TEST) $(WORLDGEN_PASS_076_TEST) $(WORLDGEN_PASS_077_TEST) $(WORLDGEN_PASS_078_TEST) $(WORLDGEN_PASS_079_TEST) $(WORLDGEN_PASS_080_TEST) $(WORLDGEN_PASS_081_TEST) $(WORLDGEN_PASS_082_TEST) $(WORLDGEN_PASS_083_TEST) $(WORLDGEN_PASS_084_TEST) $(WORLDGEN_PASS_085_TEST) $(WORLDGEN_PASS_086_TEST) $(WORLDGEN_PASS_087_TEST) $(WORLDGEN_PASS_088_TEST) $(WORLDGEN_PASS_089_TEST) $(WORLDGEN_PASS_090_TEST) $(WORLDGEN_PASS_091_TEST) $(WORLDGEN_PASS_093_TEST) $(WORLDGEN_PASS_094_TEST) $(WORLDGEN_PASS_095_TEST) $(WORLDGEN_PASS_097_TEST) $(WORLDGEN_PASS_098_TEST) $(WORLDGEN_PASS_099_TEST) $(WORLDGEN_PASS_100_TEST) $(WORLDGEN_PASS_101_TEST) $(WORLDGEN_PASS_102_TEST) $(WORLDGEN_PASS_103_TEST) $(WORLDGEN_PASS_104_TEST) $(WORLDGEN_PASS_105_TEST) $(WORLDGEN_PASS_106_TEST) \
		$(WORLDGEN_AUDIT_REGISTERED_TEST) $(WORLDGEN_GROW_TREE_TEST) \
		$(WORLDGEN_CHASM_RUNNER_TEST) $(WORLDGEN_PLACE_3X2_TEST) \
		$(WORLDGEN_CRIM_BIOME_TEST) $(WORLDGEN_DUNGEON_GEOMETRY_TEST) \
		$(WORLDGEN_BURIED_CHEST_TEST) $(WORLDGEN_DUNGEON_FURNITURE_TEST) \
		$(WORLDGEN_TILE_RULES_TEST) $(WORLDGEN_QUERIES_TEST) \
		$(WORLDGEN_TUNNELS_TEST) $(WORLDGEN_MOUNT_CAVES_TEST) \
		$(DIRT_ROCK_WALL_RUNNER_TEST) $(WOOD_TREE_WALLS_TEST) \
		$(MUDS_WALLS_IN_JUNGLE_TEST) $(WALL_FRAME_TEST) $(PLACE_WALL_TEST) \
		$(WORLDGEN_MUSHROOMS_TEST) \
		$(TILE_QUERY_FUZZ_TEST) $(TABLES_RECIPES_TEST) $(TABLES_PROJECTILE_DEFAULTS_TEST) $(PLAYER_HELPER_TEST) $(NPC_HELPER_TEST) $(TABLES_BUFF_TEST) $(TABLES_PREFIX_TEST) $(TABLES_NPC_DEFAULTS_TEST) $(TABLES_TILE_SETS_TEST) $(TABLES_WALL_SETS_TEST) $(TABLES_NPC_DROPS_TEST) $(TABLES_SHOPS_TEST) $(TABLES_MAIN_STATIC_TEST) $(TABLES_PROJ_SETS_TEST) $(TABLES_ITEM_SETS_TEST) $(TABLES_NPC_SETS_TEST) $(ITEM_DEFAULTS_TEST_BIN)
test: test-build
	@bash tests/run_tests_parallel.sh $(OUT) $(TEST_JOBS)

pilot: $(WORLDGEN_PILOT_TEST)
	@if [ -z "$(PILOT_CONF)" ]; then \
		echo "FAIL PILOT_CONF is required"; exit 2; \
	fi
	$(WORLDGEN_PILOT_TEST) --conf "$(PILOT_CONF)"

.PHONY: test-san
test-san: $(SAN_LIB) tests/worldgen_driver_test.c tests/worldgen_range.c tests/worldgen_pilot.c \
		tests/terrain_dunes_test.c tests/checkpoint_test.c \
		tests/worldgen_ocean_sand_test.c tests/worldgen_dirt_wall_backgrounds_test.c \
		tests/worldgen_sand_patches_test.c tests/worldgen_terrain_runners_test.c \
		tests/worldgen_passes_008_010_test.c tests/worldgen_passes_011_013_test.c \
		tests/worldgen_cave_tunnels_test.c tests/worldgen_pass_014_surface_caves_test.c \
		tests/worldgen_state_test.c tests/worldgen_pass_015_support_test.c \
		tests/worldgen_pass_015_wavy_caves_test.c \
		tests/worldgen_pass_016_generate_ice_biome_test.c \
		tests/worldgen_pass_017_grass_test.c \
		tests/worldgen_pass_018_jungle_test.c \
		tests/worldgen_mud_wall_runner_test.c \
		tests/worldgen_spread_grass_test.c tests/worldgen_tile_query.c \
		tests/worldgen_tile_clumps_test.c \
		tests/worldgen_pass_019_mud_caves_grass_test.c \
		tests/fast_random_test.c tests/worldgen_desert_work_test.c \
		tests/worldgen_tile_core_test.c tests/worldgen_shapes_test.c \
		tests/worldgen_actions_test.c tests/worldgen_desert_surface_test.c \
		tests/worldgen_desert_hive_test.c tests/worldgen_desert_biome_test.c \
		tests/worldgen_pass_020_full_desert_test.c \
		tests/worldgen_check_3x2_test.c \
		tests/worldgen_pass_020_trace_golden_test.c \
		tests/worldgen_island_state_test.c tests/worldgen_cloud_islands_test.c \
		tests/worldgen_pass_021_floating_islands_test.c \
		tests/worldgen_shroom_patch_test.c \
		tests/worldgen_pass_022_mushroom_patches_test.c \
		tests/worldgen_accept_test.c tests/worldgen_accept_lib.c tests/worldgen_accept.h \
		$(WORLDGEN_ACCEPT_TEST_P20) \
		tests/unified_random_large_range_test.c \
		tests/worldgen_passes_025_026_test.c tests/worldgen_passes_027_028_test.c \
		tests/worldgen_pass_031_lakes_test.c \
		tests/worldgen_passes_033_046_test.c \
		tests/worldgen_pass_035_beaches_test.c \
		tests/worldgen_pass_036_gems_test.c \
		tests/worldgen_pass_037_gravitating_sand_test.c \
		tests/worldgen_pass_034_mountain_caves_test.c \
		tests/worldgen_pass_038_ocean_caves_test.c \
		tests/worldgen_pass_039_shimmer_test.c \
		tests/worldgen_pass_029_underworld_test.c \
		tests/worldgen_pass_032_dungeon_test.c \
		tests/worldgen_pass_030_corruption_test.c \
		tests/worldgen_pass_041_pyramids_test.c \
		tests/worldgen_pass_043_living_trees_test.c \
		tests/worldgen_pass_045_altars_test.c \
		tests/worldgen_pass_047_jungle_temple_test.c \
		tests/worldgen_pass_048_hives_test.c \
		tests/worldgen_pass_049_jungle_chests_test.c \
		tests/worldgen_pass_050_settle_liquids_test.c \
		tests/worldgen_pass_051_remove_water_from_sand_test.c \
		tests/worldgen_pass_054_smooth_world_test.c \
		tests/worldgen_pass_055_waterfalls_test.c \
		tests/worldgen_pass_056_ice_test.c \
		tests/worldgen_pass_060_buried_chests_test.c \
		tests/worldgen_pass_052_oasis_test.c \
		tests/worldgen_pass_053_shell_piles_test.c \
		tests/worldgen_pass_061_surface_chests_test.c \
		tests/worldgen_pass_062_jungle_chests_placement_test.c \
		tests/worldgen_pass_063_water_chests_test.c \
		tests/worldgen_pass_064_spider_caves_test.c \
		tests/worldgen_pass_066_moss_test.c \
		tests/worldgen_pass_068_cave_walls_test.c \
		tests/worldgen_pass_070_floating_island_houses_test.c \
		tests/worldgen_pass_071_quick_cleanup_test.c \
		tests/worldgen_pass_072_pots_test.c \
		tests/worldgen_pass_073_hellforge_test.c \
		tests/worldgen_pass_074_spreading_grass_test.c \
		tests/worldgen_pass_075_surface_ore_and_stone_test.c \
		tests/worldgen_pass_076_place_fallen_log_test.c \
		tests/worldgen_pass_077_traps_test.c \
		tests/worldgen_pass_078_piles_test.c \
		tests/worldgen_pass_079_spawn_point_test.c \
		tests/worldgen_pass_080_grass_wall_test.c \
		tests/worldgen_pass_081_guide_test.c \
		tests/worldgen_pass_082_sunflowers_test.c \
		tests/worldgen_pass_083_planting_trees_test.c \
		tests/worldgen_pass_084_herbs_test.c \
		tests/worldgen_pass_085_dye_plants_test.c \
		tests/worldgen_pass_086_webs_and_honey_test.c \
		tests/worldgen_pass_087_weeds_test.c \
		tests/worldgen_pass_088_glowing_mushrooms_test.c \
		tests/worldgen_pass_089_jungle_plants_test.c \
		tests/worldgen_pass_090_vines_test.c \
		tests/worldgen_pass_091_flowers_test.c \
		tests/worldgen_pass_093_gems_in_ice_biome_test.c \
		tests/worldgen_pass_094_random_gems_test.c \
		tests/worldgen_pass_095_moss_grass_test.c \
		tests/worldgen_pass_097_larva_test.c \
		tests/worldgen_pass_098_settle_liquids_again_test.c \
		tests/worldgen_pass_099_cactus_palm_coral_test.c \
		tests/worldgen_pass_100_tile_cleanup_test.c \
		tests/worldgen_pass_101_lihzahrd_altars_test.c \
		tests/worldgen_pass_102_micro_biomes_test.c \
		tests/worldgen_pass_103_water_plants_test.c \
		tests/worldgen_pass_104_stalac_test.c \
		tests/worldgen_pass_105_remove_broken_traps_test.c \
		tests/worldgen_pass_106_final_cleanup_test.c \
		tests/worldgen_pass_057_wall_variety_test.c \
		tests/worldgen_pass_058_life_crystals_test.c \
		tests/worldgen_pass_059_statues_test.c \
		tests/worldgen_pass_065_gem_caves_test.c \
		tests/worldgen_pass_067_temple_test.c \
		tests/worldgen_pass_069_jungle_trees_test.c \
		tests/worldgen_audit_registered_test.c \
		tests/worldgen_grow_tree_test.c \
		tests/worldgen_chasm_runner_test.c \
		tests/worldgen_place_3x2_test.c \
		tests/worldgen_crim_biome_test.c \
		tests/worldgen_dungeon_geometry_test.c \
		tests/worldgen_buried_chest_test.c \
		tests/worldgen_dungeon_furniture_test.c \
		tests/worldgen_tile_rules_test.c tests/worldgen_queries_test.c \
		tests/worldgen_tunnels_test.c tests/worldgen_mount_caves_test.c \
		tests/dirt_rock_wall_runner_test.c tests/wood_tree_walls_test.c \
		tests/muds_walls_in_jungle_test.c tests/wall_frame_test.c \
		tests/place_wall_test.c \
		tests/worldgen_accept_ov_OV-PASS-092.c
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -fsanitize=address,undefined -o $(OUT)/worldgen_driver_test.asan \
		tests/worldgen_driver_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -fsanitize=undefined -o $(OUT)/worldgen_driver_test.ubsan \
		tests/worldgen_driver_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -DTR_CK_TESTING -fsanitize=address,undefined \
		-o $(OUT)/checkpoint_test.asan tests/checkpoint_test.c $(CK_SRCS) \
		sim/world/world.c sim/unified_random/unified_random.c sim/random/random.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_ocean_sand_test.asan \
		tests/worldgen_ocean_sand_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_dirt_wall_backgrounds_test.asan \
		tests/worldgen_dirt_wall_backgrounds_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_sand_patches_test.asan \
		tests/worldgen_sand_patches_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_terrain_runners_test.asan \
		tests/worldgen_terrain_runners_test.c sim/worldgen/terrain_runners.c \
		sim/worldgen/worldgen_tile_rules.c sim/worldgen/place_wall.c \
		sim/worldgen/wall_frame.c sim/worldgen/worldgen_queries.c \
		sim/world/world.c sim/numeric/numeric.c \
		sim/rng/rng_stream.c sim/unified_random/unified_random.c sim/random/random.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_passes_008_010_test.asan \
		tests/worldgen_passes_008_010_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_passes_011_013_test.asan \
		tests/worldgen_passes_011_013_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_cave_tunnels_test.asan \
		tests/worldgen_cave_tunnels_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_014_surface_caves_test.asan \
		tests/worldgen_pass_014_surface_caves_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_state_test.asan \
		tests/worldgen_state_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_015_support_test.asan \
		tests/worldgen_pass_015_support_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_015_wavy_caves_test.asan \
		tests/worldgen_pass_015_wavy_caves_test.c \
		sim/worldgen/pass_015_wavy_caves.c sim/random/random.c \
		sim/unified_random/unified_random.c sim/world/world.c \
		sim/numeric/numeric.c sim/rng/rng_stream.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_016_generate_ice_biome_test.asan \
		tests/worldgen_pass_016_generate_ice_biome_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_017_grass_test.asan \
		tests/worldgen_pass_017_grass_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -Itests -fsanitize=address,undefined \
		-o $(OUT)/worldgen_accept_test.asan \
		$(WORLDGEN_ACCEPT_TEST_P20) tests/worldgen_accept_lib.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_mud_wall_runner_test.asan \
		tests/worldgen_mud_wall_runner_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_018_jungle_test.asan \
		tests/worldgen_pass_018_jungle_test.c \
		sim/worldgen/pass_018_jungle.c sim/random/random.c \
		sim/unified_random/unified_random.c sim/world/world.c \
		sim/numeric/numeric.c sim/rng/rng_stream.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_spread_grass_test.asan \
		tests/worldgen_spread_grass_test.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_tile_query.asan \
		tests/worldgen_tile_query.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_tile_clumps_test.asan \
		tests/worldgen_tile_clumps_test.c \
		sim/worldgen/pass_019_mud_caves_grass.c sim/worldgen/tile_clumps.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_019_mud_caves_grass_test.asan \
		tests/worldgen_pass_019_mud_caves_grass_test.c \
		sim/worldgen/pass_019_mud_caves_grass.c sim/worldgen/tile_clumps.c \
		sim/worldgen/spread_grass.c sim/worldgen/tile_query.c \
		sim/worldgen/worldgen_tile_rules.c sim/world/world.c \
		sim/numeric/numeric.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/fast_random_test.asan tests/fast_random_test.c \
		$(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_desert_work_test.asan \
		tests/worldgen_desert_work_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_tile_core_test.asan \
		tests/worldgen_tile_core_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_shapes_test.asan tests/worldgen_shapes_test.c \
		$(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_actions_test.asan \
		tests/worldgen_actions_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_desert_surface_test.asan \
		tests/worldgen_desert_surface_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_desert_hive_test.asan \
		tests/worldgen_desert_hive_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_desert_biome_test.asan \
		tests/worldgen_desert_biome_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_020_full_desert_test.asan \
		tests/worldgen_pass_020_full_desert_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_check_3x2_test.asan \
		tests/worldgen_check_3x2_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_020_trace_golden_test.asan \
		tests/worldgen_pass_020_trace_golden_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_island_state_test.asan \
		tests/worldgen_island_state_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_cloud_islands_test.asan \
		tests/worldgen_cloud_islands_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_021_floating_islands_test.asan \
		tests/worldgen_pass_021_floating_islands_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_shroom_patch_test.asan \
		tests/worldgen_shroom_patch_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_022_mushroom_patches_test.asan \
		tests/worldgen_pass_022_mushroom_patches_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/unified_random_large_range_test.asan \
		tests/unified_random_large_range_test.c sim/random/random.c \
		sim/unified_random/unified_random.c sim/rng/rng_stream.c $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_passes_025_026_test.asan \
		tests/worldgen_passes_025_026_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_passes_027_028_test.asan \
		tests/worldgen_passes_027_028_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_031_lakes_test.asan \
		tests/worldgen_pass_031_lakes_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_passes_033_046_test.asan \
		tests/worldgen_passes_033_046_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_035_beaches_test.asan \
		tests/worldgen_pass_035_beaches_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_036_gems_test.asan \
		tests/worldgen_pass_036_gems_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_037_gravitating_sand_test.asan \
		tests/worldgen_pass_037_gravitating_sand_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_034_mountain_caves_test.asan \
		tests/worldgen_pass_034_mountain_caves_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_038_ocean_caves_test.asan \
		tests/worldgen_pass_038_ocean_caves_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_039_shimmer_test.asan \
		tests/worldgen_pass_039_shimmer_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_029_underworld_test.asan \
		tests/worldgen_pass_029_underworld_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_032_dungeon_test.asan \
		tests/worldgen_pass_032_dungeon_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_030_corruption_test.asan \
		tests/worldgen_pass_030_corruption_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_041_pyramids_test.asan \
		tests/worldgen_pass_041_pyramids_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_043_living_trees_test.asan \
		tests/worldgen_pass_043_living_trees_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_045_altars_test.asan \
		tests/worldgen_pass_045_altars_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_047_jungle_temple_test.asan \
		tests/worldgen_pass_047_jungle_temple_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_048_hives_test.asan \
		tests/worldgen_pass_048_hives_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_049_jungle_chests_test.asan \
		tests/worldgen_pass_049_jungle_chests_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_050_settle_liquids_test.asan \
		tests/worldgen_pass_050_settle_liquids_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_051_remove_water_from_sand_test.asan \
		tests/worldgen_pass_051_remove_water_from_sand_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_054_smooth_world_test.asan \
		tests/worldgen_pass_054_smooth_world_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_055_waterfalls_test.asan \
		tests/worldgen_pass_055_waterfalls_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_056_ice_test.asan \
		tests/worldgen_pass_056_ice_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_060_buried_chests_test.asan \
		tests/worldgen_pass_060_buried_chests_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_052_oasis_test.asan \
		tests/worldgen_pass_052_oasis_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_053_shell_piles_test.asan \
		tests/worldgen_pass_053_shell_piles_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_061_surface_chests_test.asan \
		tests/worldgen_pass_061_surface_chests_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_062_jungle_chests_placement_test.asan \
		tests/worldgen_pass_062_jungle_chests_placement_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_063_water_chests_test.asan \
		tests/worldgen_pass_063_water_chests_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_064_spider_caves_test.asan \
		tests/worldgen_pass_064_spider_caves_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_066_moss_test.asan \
		tests/worldgen_pass_066_moss_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_068_cave_walls_test.asan \
		tests/worldgen_pass_068_cave_walls_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_070_floating_island_houses_test.asan \
		tests/worldgen_pass_070_floating_island_houses_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_071_quick_cleanup_test.asan \
		tests/worldgen_pass_071_quick_cleanup_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_072_pots_test.asan \
		tests/worldgen_pass_072_pots_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_073_hellforge_test.asan \
		tests/worldgen_pass_073_hellforge_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_074_spreading_grass_test.asan \
		tests/worldgen_pass_074_spreading_grass_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_075_surface_ore_and_stone_test.asan \
		tests/worldgen_pass_075_surface_ore_and_stone_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_076_place_fallen_log_test.asan \
		tests/worldgen_pass_076_place_fallen_log_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_077_traps_test.asan \
		tests/worldgen_pass_077_traps_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_078_piles_test.asan \
		tests/worldgen_pass_078_piles_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_079_spawn_point_test.asan \
		tests/worldgen_pass_079_spawn_point_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_080_grass_wall_test.asan \
		tests/worldgen_pass_080_grass_wall_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_081_guide_test.asan \
		tests/worldgen_pass_081_guide_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_082_sunflowers_test.asan \
		tests/worldgen_pass_082_sunflowers_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_083_planting_trees_test.asan \
		tests/worldgen_pass_083_planting_trees_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_084_herbs_test.asan \
		tests/worldgen_pass_084_herbs_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_085_dye_plants_test.asan \
		tests/worldgen_pass_085_dye_plants_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_086_webs_and_honey_test.asan \
		tests/worldgen_pass_086_webs_and_honey_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_087_weeds_test.asan \
		tests/worldgen_pass_087_weeds_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_088_glowing_mushrooms_test.asan \
		tests/worldgen_pass_088_glowing_mushrooms_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_089_jungle_plants_test.asan \
		tests/worldgen_pass_089_jungle_plants_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_090_vines_test.asan \
		tests/worldgen_pass_090_vines_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_091_flowers_test.asan \
		tests/worldgen_pass_091_flowers_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_093_gems_in_ice_biome_test.asan \
		tests/worldgen_pass_093_gems_in_ice_biome_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_094_random_gems_test.asan \
		tests/worldgen_pass_094_random_gems_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_095_moss_grass_test.asan \
		tests/worldgen_pass_095_moss_grass_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_097_larva_test.asan \
		tests/worldgen_pass_097_larva_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_098_settle_liquids_again_test.asan \
		tests/worldgen_pass_098_settle_liquids_again_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_099_cactus_palm_coral_test.asan \
		tests/worldgen_pass_099_cactus_palm_coral_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_100_tile_cleanup_test.asan \
		tests/worldgen_pass_100_tile_cleanup_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_101_lihzahrd_altars_test.asan \
		tests/worldgen_pass_101_lihzahrd_altars_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_102_micro_biomes_test.asan \
		tests/worldgen_pass_102_micro_biomes_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_103_water_plants_test.asan \
		tests/worldgen_pass_103_water_plants_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_104_stalac_test.asan \
		tests/worldgen_pass_104_stalac_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_105_remove_broken_traps_test.asan \
		tests/worldgen_pass_105_remove_broken_traps_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_106_final_cleanup_test.asan \
		tests/worldgen_pass_106_final_cleanup_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-Itests -o $(OUT)/worldgen_pass_057_wall_variety_test.asan \
		tests/worldgen_pass_057_wall_variety_test.c tests/worldgen_accept_lib.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_058_life_crystals_test.asan \
		tests/worldgen_pass_058_life_crystals_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-Itests -o $(OUT)/worldgen_pass_059_statues_test.asan \
		tests/worldgen_pass_059_statues_test.c tests/worldgen_accept_lib.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_065_gem_caves_test.asan \
		tests/worldgen_pass_065_gem_caves_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_067_temple_test.asan \
		tests/worldgen_pass_067_temple_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_pass_069_jungle_trees_test.asan \
		tests/worldgen_pass_069_jungle_trees_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_audit_registered_test.asan \
		tests/worldgen_audit_registered_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_grow_tree_test.asan \
		tests/worldgen_grow_tree_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_chasm_runner_test.asan \
		tests/worldgen_chasm_runner_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_place_3x2_test.asan \
		tests/worldgen_place_3x2_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_crim_biome_test.asan \
		tests/worldgen_crim_biome_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_dungeon_geometry_test.asan \
		tests/worldgen_dungeon_geometry_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_buried_chest_test.asan \
		tests/worldgen_buried_chest_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_dungeon_furniture_test.asan \
		tests/worldgen_dungeon_furniture_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_tile_rules_test.asan tests/worldgen_tile_rules_test.c \
		sim/worldgen/worldgen_tile_rules.c
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_queries_test.asan tests/worldgen_queries_test.c \
		sim/worldgen/worldgen_queries.c sim/world/world.c
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_tunnels_test.asan tests/worldgen_tunnels_test.c \
		$(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_mount_caves_test.asan tests/worldgen_mount_caves_test.c \
		$(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/dirt_rock_wall_runner_test.asan \
		tests/dirt_rock_wall_runner_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/wood_tree_walls_test.asan tests/wood_tree_walls_test.c \
		$(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/muds_walls_in_jungle_test.asan \
		tests/muds_walls_in_jungle_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/wall_frame_test.asan tests/wall_frame_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/place_wall_test.asan tests/place_wall_test.c $(SAN_WHOLE_LIB) $(LDLIBS)
	$(CC) $(SAN_CFLAGS) -Werror -fsanitize=address,undefined \
		-o $(OUT)/worldgen_accept_ov_OV-PASS-092.asan \
		tests/worldgen_accept_ov_OV-PASS-092.c $(SAN_WHOLE_LIB) $(LDLIBS)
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
		$(OUT)/worldgen_passes_008_010_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_passes_011_013_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_cave_tunnels_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_014_surface_caves_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_state_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_015_support_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_015_wavy_caves_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/unified_random_large_range_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_016_generate_ice_biome_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_017_grass_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_accept_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_mud_wall_runner_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_018_jungle_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_spread_grass_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_tile_query.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_tile_clumps_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_019_mud_caves_grass_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/fast_random_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_desert_work_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_tile_core_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_shapes_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_actions_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_desert_surface_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_desert_hive_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_desert_biome_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_020_full_desert_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_check_3x2_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_020_trace_golden_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_island_state_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_cloud_islands_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_021_floating_islands_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_shroom_patch_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_022_mushroom_patches_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_passes_025_026_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_passes_027_028_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pass_031_lakes_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_passes_033_046_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_035_beaches_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_036_gems_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_037_gravitating_sand_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_034_mountain_caves_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_038_ocean_caves_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_039_shimmer_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_029_underworld_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_032_dungeon_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_030_corruption_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_041_pyramids_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_043_living_trees_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_045_altars_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_047_jungle_temple_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_048_hives_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_049_jungle_chests_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_050_settle_liquids_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_051_remove_water_from_sand_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_054_smooth_world_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_055_waterfalls_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_056_ice_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_060_buried_chests_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_052_oasis_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_053_shell_piles_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_061_surface_chests_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_062_jungle_chests_placement_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_063_water_chests_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_064_spider_caves_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_066_moss_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_068_cave_walls_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_070_floating_island_houses_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_071_quick_cleanup_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_072_pots_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_073_hellforge_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_074_spreading_grass_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_075_surface_ore_and_stone_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_076_place_fallen_log_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_077_traps_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_078_piles_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_079_spawn_point_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_080_grass_wall_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_081_guide_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_082_sunflowers_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_083_planting_trees_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_084_herbs_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_085_dye_plants_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_086_webs_and_honey_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_087_weeds_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_088_glowing_mushrooms_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_089_jungle_plants_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_090_vines_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_091_flowers_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_093_gems_in_ice_biome_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_094_random_gems_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_095_moss_grass_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_097_larva_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_098_settle_liquids_again_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_099_cactus_palm_coral_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_100_tile_cleanup_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_101_lihzahrd_altars_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_102_micro_biomes_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_103_water_plants_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_104_stalac_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_105_remove_broken_traps_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_106_final_cleanup_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_057_wall_variety_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_058_life_crystals_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_059_statues_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_065_gem_caves_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_067_temple_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_pass_069_jungle_trees_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_audit_registered_test.asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_grow_tree_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_chasm_runner_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_place_3x2_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_crim_biome_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_dungeon_geometry_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_buried_chest_test.asan'
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		sh -c 'cd .. && out/csrc/worldgen_dungeon_furniture_test.asan'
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

pilot-san: $(SAN_LIB) tests/worldgen_pilot.c
	@if [ -z "$(PILOT_CONF)" ]; then \
		echo "FAIL PILOT_CONF is required"; exit 2; \
	fi
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -fsanitize=address,undefined -o $(OUT)/worldgen_pilot.asan \
		tests/worldgen_pilot.c $(SAN_WHOLE_LIB) $(LDLIBS)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_pilot.asan --conf "$(PILOT_CONF)"

accept-fast: $(WORLDGEN_ACCEPT)
	@if [ -z "$(ACCEPT_CONF)" ]; then \
		echo "FAIL ACCEPT_CONF is required"; exit 2; \
	fi
	@case "$(ACCEPT_CONF)" in \
		/*) ;; \
		*) echo "FAIL ACCEPT_CONF must be an absolute path"; exit 2;; \
	esac
	$(WORLDGEN_ACCEPT) --conf "$(ACCEPT_CONF)" \
		--set validation.level=isolated

accept-inspect: $(WORLDGEN_ACCEPT)
	@if [ -z "$(ACCEPT_CONF)" ] || [ -z "$(DIFF_X)" ] || [ -z "$(DIFF_Y)" ]; then \
		echo "FAIL ACCEPT_CONF, DIFF_X, and DIFF_Y are required"; exit 2; \
	fi
	$(WORLDGEN_ACCEPT) --conf "$(ACCEPT_CONF)" \
		--set validation.level=isolated \
		--set diff.center_x="$(DIFF_X)" --set diff.center_y="$(DIFF_Y)" \
		--set diff.radius="$(or $(DIFF_RADIUS),8)" \
		--set diff.max_samples="$(or $(DIFF_MAX_SAMPLES),64)"

accept-exact: $(WORLDGEN_ACCEPT)
	@if [ -z "$(ACCEPT_CONF)" ]; then \
		echo "FAIL ACCEPT_CONF is required"; exit 2; \
	fi
	@case "$(ACCEPT_CONF)" in \
		/*) ;; \
		*) echo "FAIL ACCEPT_CONF must be an absolute path"; exit 2;; \
	esac
	$(WORLDGEN_ACCEPT) --conf "$(ACCEPT_CONF)"

accept:
	@if [ -z "$(ACCEPT_CONF)" ]; then \
		echo "FAIL ACCEPT_CONF is required"; exit 2; \
	fi
	@case "$(ACCEPT_CONF)" in \
		/*) ;; \
		*) echo "FAIL ACCEPT_CONF must be an absolute path"; exit 2;; \
	esac
	$(MAKE) test
	$(MAKE) accept-exact ACCEPT_CONF="$(ACCEPT_CONF)"
	$(MAKE) accept-san ACCEPT_CONF="$(ACCEPT_CONF)"

accept-san: tests/worldgen_accept.c tests/worldgen_accept_lib.c $(SAN_LIB) $(WG_SCHEMA)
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
		tests/worldgen_accept_lib.c $(SAN_WHOLE_LIB) $(LDLIBS)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(OUT)/worldgen_accept.asan --conf "$(ACCEPT_CONF)"

clean:
	rm -rf $(OUT)
