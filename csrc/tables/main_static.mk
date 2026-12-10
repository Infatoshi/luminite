# Type-C main_static table. Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.
MAIN_STATIC_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/main_static.jsonl
MAIN_STATIC_MANIFEST ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world/manifest.json
MAIN_STATIC_HDR := include/terraria/tables/main_static.h
MAIN_STATIC_SRC := sim/tables/main_static.c
MAIN_STATIC_DUMP_SRC := tests/tables_main_static_dump.c
TABLES_MAIN_STATIC_DUMP := $(OUT)/tables_main_static_dump
TABLES_MAIN_STATIC_TEST := $(OUT)/tables_main_static_test

.PHONY: tables-main_static-gen tables-main_static-check
TABLE_CHECKS += tables-main_static-check

tables-main_static-gen: $(GEN_WORLD_TABLES)
	$(GEN_WORLD_TABLES) main-static --dump $(MAIN_STATIC_DUMP) --manifest $(MAIN_STATIC_MANIFEST) --out-c $(MAIN_STATIC_SRC) --out-h $(MAIN_STATIC_HDR) --out-dump $(MAIN_STATIC_DUMP_SRC)

$(OUT)/stamps/tables-main_static.gen: $(GEN_WORLD_TABLES) $(wildcard $(MAIN_STATIC_DUMP)) $(MAIN_STATIC_MANIFEST)
	$(GEN_WORLD_TABLES) main-static --dump $(MAIN_STATIC_DUMP) --manifest $(MAIN_STATIC_MANIFEST) --out-c $(MAIN_STATIC_SRC) --out-h $(MAIN_STATIC_HDR) --out-dump $(MAIN_STATIC_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(MAIN_STATIC_HDR) $(MAIN_STATIC_SRC) $(MAIN_STATIC_DUMP_SRC): $(OUT)/stamps/tables-main_static.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-main_static.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TABLES_MAIN_STATIC_DUMP): $(MAIN_STATIC_DUMP_SRC) $(MAIN_STATIC_SRC) $(MAIN_STATIC_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(MAIN_STATIC_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_MAIN_STATIC_TEST): tests/tables_main_static_test.c $(MAIN_STATIC_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_main_static_test.c $(WHOLE_LIB) $(LDLIBS)

tables-main_static-check: $(TABLES_MAIN_STATIC_DUMP) $(GENTABLE)
	$(GENTABLE) --table main_static --dump $(MAIN_STATIC_DUMP) --check-bin $(abspath $(TABLES_MAIN_STATIC_DUMP))
