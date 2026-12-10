# Type-C projectile_defaults table. Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.
PROJ_DEF_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_entities/projectile_defaults.jsonl
PROJ_DEF_MANIFEST ?= $(LUMINITE_ROOT)/out/cs/tables/dump_entities/manifest.json
PROJ_DEF_HDR := include/terraria/tables/projectile_defaults.h
PROJ_DEF_SRC := sim/tables/projectile_defaults.c
PROJ_DEF_DUMP_SRC := tests/tables_projectile_defaults_dump.c
PROJ_DEF_DUMP_BIN := $(OUT)/tables_projectile_defaults_dump
TABLES_PROJECTILE_DEFAULTS_TEST := $(OUT)/tables_projectile_defaults_test

.PHONY: tables-projectile_defaults-gen tables-projectile_defaults-check
TABLE_CHECKS += tables-projectile_defaults-check

tables-projectile_defaults-gen: $(GEN_PROJ_ITEM)
	$(GEN_PROJ_ITEM) projectile-defaults --dump $(PROJ_DEF_DUMP) --manifest $(PROJ_DEF_MANIFEST) --out-c $(PROJ_DEF_SRC) --out-h $(PROJ_DEF_HDR) --out-dump-c $(PROJ_DEF_DUMP_SRC)

$(OUT)/stamps/tables-projectile_defaults.gen: $(GEN_PROJ_ITEM) $(wildcard $(PROJ_DEF_DUMP)) $(PROJ_DEF_MANIFEST)
	$(GEN_PROJ_ITEM) projectile-defaults --dump $(PROJ_DEF_DUMP) --manifest $(PROJ_DEF_MANIFEST) --out-c $(PROJ_DEF_SRC) --out-h $(PROJ_DEF_HDR) --out-dump-c $(PROJ_DEF_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

$(PROJ_DEF_HDR) $(PROJ_DEF_SRC) $(PROJ_DEF_DUMP_SRC): $(OUT)/stamps/tables-projectile_defaults.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-projectile_defaults.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(PROJ_DEF_DUMP_BIN): $(PROJ_DEF_DUMP_SRC) $(PROJ_DEF_SRC) $(PROJ_DEF_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(PROJ_DEF_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_PROJECTILE_DEFAULTS_TEST): tests/tables_projectile_defaults_test.c $(PROJ_DEF_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_projectile_defaults_test.c $(WHOLE_LIB) $(LDLIBS)

tables-projectile_defaults-check: $(PROJ_DEF_DUMP_BIN) $(GENTABLE)
	$(GENTABLE) --table projectile_defaults --dump $(PROJ_DEF_DUMP) --check-bin $(abspath $(PROJ_DEF_DUMP_BIN))
