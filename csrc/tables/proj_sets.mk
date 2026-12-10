# ProjectileID.Sets plus Main.proj* per-id tables.
# Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.

PROJ_SETS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/proj_sets.jsonl
PROJ_SETS_C := sim/tables/proj_sets.c
PROJ_SETS_H := include/terraria/tables/proj_sets.h
PROJ_SETS_DUMP_SRC := tests/tables_proj_sets_dump.c
PROJ_SETS_DUMP_BIN := $(OUT)/tables_proj_sets_dump
TABLES_PROJ_SETS_TEST := $(OUT)/tables_proj_sets_test

.PHONY: tables-proj_sets-gen tables-proj_sets-check

TABLE_CHECKS += tables-proj_sets-check

tables-proj_sets-gen: $(GENTABLE)
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table proj_sets --dump $(PROJ_SETS_DUMP) --out-c $(PROJ_SETS_C) --out-h $(PROJ_SETS_H) --out-dump $(PROJ_SETS_DUMP_SRC)

$(OUT)/stamps/tables-proj_sets.gen: $(GENTABLE) $(wildcard $(PROJ_SETS_DUMP))
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table proj_sets --dump $(PROJ_SETS_DUMP) --out-c $(PROJ_SETS_C) --out-h $(PROJ_SETS_H) --out-dump $(PROJ_SETS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(PROJ_SETS_C) $(PROJ_SETS_H) $(PROJ_SETS_DUMP_SRC): $(OUT)/stamps/tables-proj_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-proj_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(PROJ_SETS_DUMP_BIN): $(PROJ_SETS_DUMP_SRC) $(PROJ_SETS_C) $(PROJ_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(PROJ_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_PROJ_SETS_TEST): tests/tables_proj_sets_test.c $(PROJ_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_proj_sets_test.c $(WHOLE_LIB) $(LDLIBS)

tables-proj_sets-check: $(PROJ_SETS_DUMP_BIN) $(GENTABLE)
	$(GENTABLE) --table proj_sets --dump $(PROJ_SETS_DUMP) --check-bin $(abspath $(PROJ_SETS_DUMP_BIN))
