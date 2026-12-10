# TileID.Sets plus Main.tile* per-id tables.
# Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.

TILE_SETS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/tile_sets.jsonl
TILE_SETS_C := sim/tables/tile_sets.c
TILE_SETS_H := include/terraria/tables/tile_sets.h
TILE_SETS_DUMP_SRC := tests/tables_tile_sets_dump.c
TILE_SETS_DUMP_BIN := $(OUT)/tables_tile_sets_dump
TABLES_TILE_SETS_TEST := $(OUT)/tables_tile_sets_test

.PHONY: tables-tile_sets-gen tables-tile_sets-check

TABLE_CHECKS += tables-tile_sets-check

tables-tile_sets-gen: $(GENTABLE)
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table tile_sets --dump $(TILE_SETS_DUMP) --out-c $(TILE_SETS_C) --out-h $(TILE_SETS_H) --out-dump $(TILE_SETS_DUMP_SRC)

$(OUT)/stamps/tables-tile_sets.gen: $(GENTABLE) $(wildcard $(TILE_SETS_DUMP))
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table tile_sets --dump $(TILE_SETS_DUMP) --out-c $(TILE_SETS_C) --out-h $(TILE_SETS_H) --out-dump $(TILE_SETS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(TILE_SETS_C) $(TILE_SETS_H) $(TILE_SETS_DUMP_SRC): $(OUT)/stamps/tables-tile_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-tile_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TILE_SETS_DUMP_BIN): $(TILE_SETS_DUMP_SRC) $(TILE_SETS_C) $(TILE_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(TILE_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_TILE_SETS_TEST): tests/tables_tile_sets_test.c $(TILE_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_tile_sets_test.c $(WHOLE_LIB) $(LDLIBS)

tables-tile_sets-check: $(TILE_SETS_DUMP_BIN) $(GENTABLE) tables-wall_sets-check
	$(GENTABLE) --table tile_sets --dump $(TILE_SETS_DUMP) --check-bin $(abspath $(TILE_SETS_DUMP_BIN))
