# ItemID.Sets per-id tables.
# Included from hellstone/Makefile via `include $(wildcard tables/*.mk)`.

ITEM_SETS_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/item_sets.jsonl
ITEM_SETS_GEN := tools/tables/gen_item_sets.py
ITEM_SETS_CHECK := tools/tables/check_item_sets.py
ITEM_SETS_C := src/tables/item_sets.c
ITEM_SETS_H := include/terraria/tables/item_sets.h
ITEM_SETS_DUMP_SRC := tests/tables_item_sets_dump.c
ITEM_SETS_DUMP_BIN := $(OUT)/tables_item_sets_dump
TABLES_ITEM_SETS_TEST := $(OUT)/tables_item_sets_test

ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
endif
ifeq ($(origin CFLAGS),undefined)
CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wno-unused-parameter -ffp-contract=off -Iinclude -Werror
endif
ifeq ($(origin COMPILE_CC),undefined)
COMPILE_CC := $(CC)
endif
ifeq ($(origin LDLIBS),undefined)
LDLIBS := -lm
endif

.PHONY: tables-item_sets-gen tables-item_sets-check

TABLE_CHECKS += tables-item_sets-check

tables-item_sets-gen: $(ITEM_SETS_GEN) tools/tables/gen_common.py
	@mkdir -p src/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(ITEM_SETS_GEN) --dump $(ITEM_SETS_DUMP)

# Outputs follow a stamp so a no-op make does not rerun the generator.
$(OUT)/stamps/tables-item_sets.gen: $(ITEM_SETS_GEN) tools/tables/gen_common.py $(ITEM_SETS_DUMP) tools/tables/tablegen.py
	@mkdir -p src/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(ITEM_SETS_GEN) --dump $(ITEM_SETS_DUMP)
	@mkdir -p $(@D) && touch $@

$(ITEM_SETS_C) $(ITEM_SETS_H) $(ITEM_SETS_DUMP_SRC): $(OUT)/stamps/tables-item_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-item_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(ITEM_SETS_DUMP_BIN): $(ITEM_SETS_DUMP_SRC) $(ITEM_SETS_C) $(ITEM_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(ITEM_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_ITEM_SETS_TEST): tests/tables_item_sets_test.c $(ITEM_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_item_sets_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-item_sets-check: $(ITEM_SETS_DUMP_BIN)
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(ITEM_SETS_CHECK) \
		--dump $(ITEM_SETS_DUMP) --bin $(abspath $(ITEM_SETS_DUMP_BIN))
