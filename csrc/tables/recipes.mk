# Type-C recipes table. Included from csrc/Makefile via `include $(wildcard tables/*.mk)`.
RECIPES_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world_0098/recipes.jsonl
RECIPES_MANIFEST ?= $(LUMINITE_ROOT)/out/cs/tables/dump_world_0098/manifest.json
RECIPES_HDR := include/terraria/tables/recipes.h
RECIPES_SRC := sim/tables/recipes.c
TABLES_RECIPES_DUMP := $(OUT)/tables_recipes_dump
TABLES_RECIPES_TEST := $(OUT)/tables_recipes_test

.PHONY: tables-recipes-gen tables-recipes-check
TABLE_CHECKS += tables-recipes-check

tables-recipes-gen: $(GEN_WORLD_TABLES)
	$(GEN_WORLD_TABLES) recipes --dump $(RECIPES_DUMP) --manifest $(RECIPES_MANIFEST) --out-c $(RECIPES_SRC) --out-h $(RECIPES_HDR)

$(OUT)/stamps/tables-recipes.gen: $(GEN_WORLD_TABLES) $(wildcard $(RECIPES_DUMP)) $(RECIPES_MANIFEST)
	$(GEN_WORLD_TABLES) recipes --dump $(RECIPES_DUMP) --manifest $(RECIPES_MANIFEST) --out-c $(RECIPES_SRC) --out-h $(RECIPES_HDR)
	@mkdir -p $(@D) && touch $@

$(RECIPES_HDR) $(RECIPES_SRC): $(OUT)/stamps/tables-recipes.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-recipes.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TABLES_RECIPES_DUMP): tests/tables_recipes_dump.c $(RECIPES_SRC) $(RECIPES_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_recipes_dump.c $(WHOLE_LIB) $(LDLIBS)

$(TABLES_RECIPES_TEST): tests/tables_recipes_test.c $(RECIPES_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_recipes_test.c $(WHOLE_LIB) $(LDLIBS)

tables-recipes-check: $(TABLES_RECIPES_DUMP) $(GENTABLE)
	$(GENTABLE) --table recipes --dump $(RECIPES_DUMP) --check-bin $(abspath $(TABLES_RECIPES_DUMP))
