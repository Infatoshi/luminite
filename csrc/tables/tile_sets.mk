# TileID.Sets plus Main.tile* per-id tables.
# Included from hellstone/Makefile via `include $(wildcard tables/*.mk)`.

TILE_SETS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/tile_sets.jsonl
TILE_SETS_GEN := tools/tables/gen_tile_sets.py
TILE_SETS_CHECK := tools/tables/check_tile_sets.py
TILE_SETS_C := sim/tables/tile_sets.c
TILE_SETS_H := include/terraria/tables/tile_sets.h
TILE_SETS_DUMP_SRC := tests/tables_tile_sets_dump.c
TILE_SETS_DUMP_BIN := $(OUT)/tables_tile_sets_dump
TABLES_TILE_SETS_TEST := $(OUT)/tables_tile_sets_test

ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
endif
ifeq ($(origin CFLAGS),undefined)
CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wno-unused-parameter -ffp-contract=off -Iinclude -Werror
endif
ifeq ($(origin COMPILE_CC),undefined)
COMPILE_CC := $(CC)
endif
ifeq ($(origin LDLIBS),undefined)
LDLIBS := -lm
endif

.PHONY: tables-tile_sets-gen tables-tile_sets-check

TABLE_CHECKS += tables-tile_sets-check

tables-tile_sets-gen: $(TILE_SETS_GEN) tools/tables/gen_common.py
	@mkdir -p sim/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(TILE_SETS_GEN) --dump $(TILE_SETS_DUMP)

# Outputs follow a stamp so a no-op make does not rerun the generator.
$(OUT)/stamps/tables-tile_sets.gen: $(TILE_SETS_GEN) tools/tables/gen_common.py $(wildcard $(TILE_SETS_DUMP)) tools/tables/tablegen.py
	@mkdir -p sim/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(TILE_SETS_GEN) --dump $(TILE_SETS_DUMP)
	@mkdir -p $(@D) && touch $@

$(TILE_SETS_C) $(TILE_SETS_H) $(TILE_SETS_DUMP_SRC): $(OUT)/stamps/tables-tile_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-tile_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TILE_SETS_DUMP_BIN): $(TILE_SETS_DUMP_SRC) $(TILE_SETS_C) $(TILE_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(TILE_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_TILE_SETS_TEST): tests/tables_tile_sets_test.c $(TILE_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_tile_sets_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-tile_sets-check: $(TILE_SETS_DUMP_BIN) tables-wall_sets-check
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(TILE_SETS_CHECK) \
		--dump $(TILE_SETS_DUMP) --bin $(abspath $(TILE_SETS_DUMP_BIN))
