# Type-C npc_defaults table. Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.
NPC_DEFAULTS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_entities/npc_defaults.jsonl
NPC_DEFAULTS_MANIFEST ?= $(LUMINITE_ROOT)/out/cs/tables/dump_entities/manifest.json
NPC_DEFAULTS_HDR := include/terraria/tables/npc_defaults.h
NPC_DEFAULTS_SRC := sim/tables/npc_defaults.c
NPC_DEFAULTS_DUMP_SRC := tests/tables_npc_defaults_dump.c
NPC_DEFAULTS_DUMP_BIN := $(OUT)/tables_npc_defaults_dump
TABLES_NPC_DEFAULTS_TEST := $(OUT)/tables_npc_defaults_test

.PHONY: tables-npc_defaults-gen tables-npc_defaults-check
TABLE_CHECKS += tables-npc_defaults-check

tables-npc_defaults-gen: $(GEN_SHOPS_NPC)
	$(GEN_SHOPS_NPC) npc-defaults --dump $(NPC_DEFAULTS_DUMP) --manifest $(NPC_DEFAULTS_MANIFEST) --out-c $(NPC_DEFAULTS_SRC) --out-h $(NPC_DEFAULTS_HDR) --out-dump $(NPC_DEFAULTS_DUMP_SRC)

$(OUT)/stamps/tables-npc_defaults.gen: $(GEN_SHOPS_NPC) $(wildcard $(NPC_DEFAULTS_DUMP)) $(NPC_DEFAULTS_MANIFEST)
	$(GEN_SHOPS_NPC) npc-defaults --dump $(NPC_DEFAULTS_DUMP) --manifest $(NPC_DEFAULTS_MANIFEST) --out-c $(NPC_DEFAULTS_SRC) --out-h $(NPC_DEFAULTS_HDR) --out-dump $(NPC_DEFAULTS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(NPC_DEFAULTS_HDR) $(NPC_DEFAULTS_SRC) $(NPC_DEFAULTS_DUMP_SRC): $(OUT)/stamps/tables-npc_defaults.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-npc_defaults.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(NPC_DEFAULTS_DUMP_BIN): $(NPC_DEFAULTS_DUMP_SRC) $(NPC_DEFAULTS_SRC) $(NPC_DEFAULTS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(NPC_DEFAULTS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_NPC_DEFAULTS_TEST): tests/tables_npc_defaults_test.c $(NPC_DEFAULTS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_npc_defaults_test.c $(WHOLE_LIB) $(LDLIBS)

tables-npc_defaults-check: $(NPC_DEFAULTS_DUMP_BIN) $(GENTABLE)
	$(GENTABLE) --table npc_defaults --dump $(NPC_DEFAULTS_DUMP) --check-bin $(abspath $(NPC_DEFAULTS_DUMP_BIN))
