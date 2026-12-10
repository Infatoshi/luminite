# ItemID.Sets per-id tables.
# Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.

ITEM_SETS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/item_sets.jsonl
ITEM_SETS_C := sim/tables/item_sets.c
ITEM_SETS_H := include/terraria/tables/item_sets.h
ITEM_SETS_DUMP_SRC := tests/tables_item_sets_dump.c
ITEM_SETS_DUMP_BIN := $(OUT)/tables_item_sets_dump
TABLES_ITEM_SETS_TEST := $(OUT)/tables_item_sets_test

.PHONY: tables-item_sets-gen tables-item_sets-check

TABLE_CHECKS += tables-item_sets-check

tables-item_sets-gen: $(GENTABLE)
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table item_sets --dump $(ITEM_SETS_DUMP) --out-c $(ITEM_SETS_C) --out-h $(ITEM_SETS_H) --out-dump $(ITEM_SETS_DUMP_SRC)

$(OUT)/stamps/tables-item_sets.gen: $(GENTABLE) $(wildcard $(ITEM_SETS_DUMP))
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table item_sets --dump $(ITEM_SETS_DUMP) --out-c $(ITEM_SETS_C) --out-h $(ITEM_SETS_H) --out-dump $(ITEM_SETS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(ITEM_SETS_C) $(ITEM_SETS_H) $(ITEM_SETS_DUMP_SRC): $(OUT)/stamps/tables-item_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-item_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(ITEM_SETS_DUMP_BIN): $(ITEM_SETS_DUMP_SRC) $(ITEM_SETS_C) $(ITEM_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(ITEM_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_ITEM_SETS_TEST): tests/tables_item_sets_test.c $(ITEM_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_item_sets_test.c $(WHOLE_LIB) $(LDLIBS)

tables-item_sets-check: $(ITEM_SETS_DUMP_BIN) $(GENTABLE)
	$(GENTABLE) --table item_sets --dump $(ITEM_SETS_DUMP) --check-bin $(abspath $(ITEM_SETS_DUMP_BIN))
