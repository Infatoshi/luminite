# WallID.Sets plus Main.wall* per-id tables.
# Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.

WALL_SETS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/wall_sets.jsonl
WALL_SETS_C := sim/tables/wall_sets.c
WALL_SETS_H := include/terraria/tables/wall_sets.h
WALL_SETS_DUMP_SRC := tests/tables_wall_sets_dump.c
WALL_SETS_DUMP_BIN := $(OUT)/tables_wall_sets_dump
TABLES_WALL_SETS_TEST := $(OUT)/tables_wall_sets_test

.PHONY: tables-wall_sets-gen tables-wall_sets-check

TABLE_CHECKS += tables-wall_sets-check

tables-wall_sets-gen: $(GENTABLE)
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table wall_sets --dump $(WALL_SETS_DUMP) --out-c $(WALL_SETS_C) --out-h $(WALL_SETS_H) --out-dump $(WALL_SETS_DUMP_SRC)

$(OUT)/stamps/tables-wall_sets.gen: $(GENTABLE) $(wildcard $(WALL_SETS_DUMP))
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table wall_sets --dump $(WALL_SETS_DUMP) --out-c $(WALL_SETS_C) --out-h $(WALL_SETS_H) --out-dump $(WALL_SETS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(WALL_SETS_C) $(WALL_SETS_H) $(WALL_SETS_DUMP_SRC): $(OUT)/stamps/tables-wall_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-wall_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(WALL_SETS_DUMP_BIN): $(WALL_SETS_DUMP_SRC) $(WALL_SETS_C) $(WALL_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(WALL_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_WALL_SETS_TEST): tests/tables_wall_sets_test.c $(WALL_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_wall_sets_test.c $(WHOLE_LIB) $(LDLIBS)

tables-wall_sets-check: $(WALL_SETS_DUMP_BIN) $(GENTABLE)
	$(GENTABLE) --table wall_sets --dump $(WALL_SETS_DUMP) --check-bin $(abspath $(WALL_SETS_DUMP_BIN))
