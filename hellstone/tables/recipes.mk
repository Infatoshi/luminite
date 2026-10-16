# Recipes table generator and dump-equality gate.
# Parent Makefile includes this via `include $(wildcard tables/*.mk)`.

ifeq ($(origin CFLAGS),undefined)
CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wno-unused-parameter -ffp-contract=off -Iinclude -Werror
endif
ifeq ($(origin OUT),undefined)
OUT := ../out/hellstone
endif
ifeq ($(origin COMPILE_CC),undefined)
COMPILE_CC := $(CC)
endif
ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
endif
ifeq ($(origin LDLIBS),undefined)
LDLIBS := -lm
endif
ifeq ($(origin WHOLE_LIB),undefined)
WHOLE_LIB := -Wl,--whole-archive $(LIB) -Wl,--no-whole-archive
endif

RECIPES_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world_0098/recipes.jsonl
RECIPES_MANIFEST ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world_0098/manifest.json
RECIPES_GEN := tools/tables/gen_recipes.py
RECIPES_CHECK := tools/tables/check_recipes.py
RECIPES_HDR := include/terraria/tables/recipes.h
RECIPES_SRC := src/tables/recipes.c
TABLES_RECIPES_DUMP := $(OUT)/tables_recipes_dump
TABLES_RECIPES_TEST := $(OUT)/tables_recipes_test

.PHONY: tables-recipes-gen tables-recipes-check

tables-recipes-gen:
	$(UV_PYTHON) -B $(RECIPES_GEN) \
		--dump $(RECIPES_DUMP) \
		--manifest $(RECIPES_MANIFEST) \
		--header $(RECIPES_HDR) \
		--source $(RECIPES_SRC)

$(OUT)/stamps/tables-recipes.gen: $(RECIPES_GEN) $(RECIPES_DUMP) $(RECIPES_MANIFEST) tools/tables/tablegen.py tools/tables/gen_common.py
	$(UV_PYTHON) -B $(RECIPES_GEN) \
		--dump $(RECIPES_DUMP) \
		--manifest $(RECIPES_MANIFEST) \
		--header $(RECIPES_HDR) \
		--source $(RECIPES_SRC)
	@mkdir -p $(@D) && touch $@

# Outputs follow the stamp; the generator rewrites a file only when its
# text changes, so an unchanged table does not rebuild its dependents.
$(RECIPES_HDR) $(RECIPES_SRC): $(OUT)/stamps/tables-recipes.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-recipes.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TABLES_RECIPES_DUMP): tests/tables_recipes_dump.c $(RECIPES_SRC) $(RECIPES_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_recipes_dump.c \
		$(WHOLE_LIB) $(LDLIBS)

$(TABLES_RECIPES_TEST): tests/tables_recipes_test.c $(RECIPES_SRC) $(RECIPES_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_recipes_test.c $(RECIPES_SRC)

tables-recipes-check: $(TABLES_RECIPES_DUMP)
	$(UV_PYTHON) -B $(RECIPES_CHECK) \
		--dump $(RECIPES_DUMP) \
		--manifest $(RECIPES_MANIFEST) \
		--bin $(abspath $(TABLES_RECIPES_DUMP)) \
		--gen $(RECIPES_GEN)

TABLE_CHECKS += tables-recipes-check
