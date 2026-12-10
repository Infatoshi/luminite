# NPCID.Sets plus Main.npc* per-id tables.
# Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.

NPC_SETS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/npc_sets.jsonl
NPC_SETS_C := sim/tables/npc_sets.c
NPC_SETS_H := include/terraria/tables/npc_sets.h
NPC_SETS_DUMP_SRC := tests/tables_npc_sets_dump.c
NPC_SETS_DUMP_BIN := $(OUT)/tables_npc_sets_dump
TABLES_NPC_SETS_TEST := $(OUT)/tables_npc_sets_test

.PHONY: tables-npc_sets-gen tables-npc_sets-check

TABLE_CHECKS += tables-npc_sets-check

tables-npc_sets-gen: $(GENTABLE)
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table npc_sets --dump $(NPC_SETS_DUMP) --out-c $(NPC_SETS_C) --out-h $(NPC_SETS_H) --out-dump $(NPC_SETS_DUMP_SRC)

$(OUT)/stamps/tables-npc_sets.gen: $(GENTABLE) $(wildcard $(NPC_SETS_DUMP))
	@mkdir -p sim/tables include/terraria/tables
	$(GENTABLE) --table npc_sets --dump $(NPC_SETS_DUMP) --out-c $(NPC_SETS_C) --out-h $(NPC_SETS_H) --out-dump $(NPC_SETS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(NPC_SETS_C) $(NPC_SETS_H) $(NPC_SETS_DUMP_SRC): $(OUT)/stamps/tables-npc_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-npc_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(NPC_SETS_DUMP_BIN): $(NPC_SETS_DUMP_SRC) $(NPC_SETS_C) $(NPC_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(NPC_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_NPC_SETS_TEST): tests/tables_npc_sets_test.c $(NPC_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_npc_sets_test.c $(WHOLE_LIB) $(LDLIBS)

tables-npc_sets-check: $(NPC_SETS_DUMP_BIN) $(GENTABLE)
	$(GENTABLE) --table npc_sets --dump $(NPC_SETS_DUMP) --check-bin $(abspath $(NPC_SETS_DUMP_BIN))
