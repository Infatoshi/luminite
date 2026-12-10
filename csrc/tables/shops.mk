# Type-C shops table. Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.
SHOPS_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/shops.jsonl
SHOPS_MANIFEST ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/manifest.json
SHOPS_HDR := include/terraria/tables/shops.h
SHOPS_SRC := sim/tables/shops.c
SHOPS_DUMP_SRC := tests/tables_shops_dump.c
TABLES_SHOPS_DUMP := $(OUT)/tables_shops_dump
TABLES_SHOPS_TEST := $(OUT)/tables_shops_test

.PHONY: tables-shops-gen tables-shops-check
TABLE_CHECKS += tables-shops-check

tables-shops-gen: $(GEN_SHOPS_NPC)
	$(GEN_SHOPS_NPC) shops --dump $(SHOPS_DUMP) --manifest $(SHOPS_MANIFEST) --out-c $(SHOPS_SRC) --out-h $(SHOPS_HDR) --out-dump $(SHOPS_DUMP_SRC)

$(OUT)/stamps/tables-shops.gen: $(GEN_SHOPS_NPC) $(wildcard $(SHOPS_DUMP)) $(SHOPS_MANIFEST)
	$(GEN_SHOPS_NPC) shops --dump $(SHOPS_DUMP) --manifest $(SHOPS_MANIFEST) --out-c $(SHOPS_SRC) --out-h $(SHOPS_HDR) --out-dump $(SHOPS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(SHOPS_HDR) $(SHOPS_SRC) $(SHOPS_DUMP_SRC): $(OUT)/stamps/tables-shops.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-shops.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TABLES_SHOPS_DUMP): $(SHOPS_DUMP_SRC) $(SHOPS_SRC) $(SHOPS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(SHOPS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_SHOPS_TEST): tests/tables_shops_test.c $(SHOPS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_shops_test.c $(WHOLE_LIB) $(LDLIBS)

tables-shops-check: $(TABLES_SHOPS_DUMP) $(GENTABLE) tables-main_static-check
	$(GENTABLE) --table shops --dump $(SHOPS_DUMP) --check-bin $(abspath $(TABLES_SHOPS_DUMP))
