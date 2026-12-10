# Type-C item_defaults table. Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.
ITEM_DEFAULTS_JSONL ?= $(LUMINITE_ROOT)/out/cs/tables/dump_entities/item_defaults.jsonl
ITEM_DEFAULTS_MANIFEST ?= $(LUMINITE_ROOT)/out/cs/tables/dump_entities/manifest.json
ITEM_DEFAULTS_HDR := include/terraria/tables/item_defaults.h
ITEM_DEFAULTS_SRC := sim/tables/item_defaults.c
ITEM_DEFAULTS_DUMP_SRC := tests/tables_item_defaults_dump.c
ITEM_DEFAULTS_DUMP_BIN := $(OUT)/tables_item_defaults_dump
TABLES_ITEM_DEFAULTS_TEST := $(OUT)/tables_item_defaults_test

.PHONY: tables-item_defaults-gen tables-item_defaults-check tables-item_defaults-test
TABLE_CHECKS += tables-item_defaults-check

tables-item_defaults-gen: $(GEN_PROJ_ITEM)
	$(GEN_PROJ_ITEM) item-defaults --dump $(ITEM_DEFAULTS_JSONL) --manifest $(ITEM_DEFAULTS_MANIFEST) --out-c $(ITEM_DEFAULTS_SRC) --out-h $(ITEM_DEFAULTS_HDR) --out-dump-c $(ITEM_DEFAULTS_DUMP_SRC)

$(OUT)/stamps/tables-item_defaults.gen: $(GEN_PROJ_ITEM) $(wildcard $(ITEM_DEFAULTS_JSONL)) $(ITEM_DEFAULTS_MANIFEST)
	$(GEN_PROJ_ITEM) item-defaults --dump $(ITEM_DEFAULTS_JSONL) --manifest $(ITEM_DEFAULTS_MANIFEST) --out-c $(ITEM_DEFAULTS_SRC) --out-h $(ITEM_DEFAULTS_HDR) --out-dump-c $(ITEM_DEFAULTS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(ITEM_DEFAULTS_SRC) $(ITEM_DEFAULTS_HDR) $(ITEM_DEFAULTS_DUMP_SRC): $(OUT)/stamps/tables-item_defaults.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-item_defaults.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(ITEM_DEFAULTS_DUMP_BIN): $(ITEM_DEFAULTS_DUMP_SRC) $(ITEM_DEFAULTS_SRC) $(ITEM_DEFAULTS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(ITEM_DEFAULTS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_ITEM_DEFAULTS_TEST): tests/tables_item_defaults_test.c $(ITEM_DEFAULTS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_item_defaults_test.c $(WHOLE_LIB) $(LDLIBS)

tables-item_defaults-test: $(TABLES_ITEM_DEFAULTS_TEST)
	$(TABLES_ITEM_DEFAULTS_TEST)

tables-item_defaults-check: $(ITEM_DEFAULTS_DUMP_BIN) $(GENTABLE)
	$(GENTABLE) --table item_defaults --dump $(ITEM_DEFAULTS_JSONL) --check-bin $(abspath $(ITEM_DEFAULTS_DUMP_BIN))
