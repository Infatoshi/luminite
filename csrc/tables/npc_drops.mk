# Type-C npc_drops table. Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.
NPC_DROPS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/npc_drops.jsonl
NPC_DROPS_MANIFEST ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/manifest.json
NPC_DROPS_HDR := include/terraria/tables/npc_drops.h
NPC_DROPS_SRC := sim/tables/npc_drops.c
TABLES_NPC_DROPS_DUMP := $(OUT)/tables_npc_drops_dump
TABLES_NPC_DROPS_TEST := $(OUT)/tables_npc_drops_test

.PHONY: tables-npc_drops-gen tables-npc_drops-check
TABLE_CHECKS += tables-npc_drops-check

tables-npc_drops-gen: $(GEN_WORLD_TABLES)
	$(GEN_WORLD_TABLES) npc-drops --dump $(NPC_DROPS_DUMP) --manifest $(NPC_DROPS_MANIFEST) --out-c $(NPC_DROPS_SRC) --out-h $(NPC_DROPS_HDR)

$(OUT)/stamps/tables-npc_drops.gen: $(GEN_WORLD_TABLES) $(wildcard $(NPC_DROPS_DUMP)) $(NPC_DROPS_MANIFEST)
	$(GEN_WORLD_TABLES) npc-drops --dump $(NPC_DROPS_DUMP) --manifest $(NPC_DROPS_MANIFEST) --out-c $(NPC_DROPS_SRC) --out-h $(NPC_DROPS_HDR)
	@mkdir -p $(@D) && touch $@

$(NPC_DROPS_HDR) $(NPC_DROPS_SRC): $(OUT)/stamps/tables-npc_drops.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-npc_drops.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TABLES_NPC_DROPS_DUMP): tests/tables_npc_drops_dump.c $(NPC_DROPS_SRC) $(NPC_DROPS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_npc_drops_dump.c $(WHOLE_LIB) $(LDLIBS)

$(TABLES_NPC_DROPS_TEST): tests/tables_npc_drops_test.c $(NPC_DROPS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_npc_drops_test.c $(WHOLE_LIB) $(LDLIBS)

tables-npc_drops-check: $(TABLES_NPC_DROPS_DUMP) $(GENTABLE)
	$(GENTABLE) --table npc_drops --dump $(NPC_DROPS_DUMP) --check-bin $(abspath $(TABLES_NPC_DROPS_DUMP))
