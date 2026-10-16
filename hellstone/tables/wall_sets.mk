# WallID.Sets plus Main.wall* per-id tables.
# Included from hellstone/Makefile via `include $(wildcard tables/*.mk)`.

WALL_SETS_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/wall_sets.jsonl
WALL_SETS_GEN := tools/tables/gen_wall_sets.py
WALL_SETS_CHECK := tools/tables/check_wall_sets.py
WALL_SETS_C := src/tables/wall_sets.c
WALL_SETS_H := include/terraria/tables/wall_sets.h
WALL_SETS_DUMP_SRC := tests/tables_wall_sets_dump.c
WALL_SETS_DUMP_BIN := $(OUT)/tables_wall_sets_dump
TABLES_WALL_SETS_TEST := $(OUT)/tables_wall_sets_test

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

.PHONY: tables-wall_sets-gen tables-wall_sets-check

TABLE_CHECKS += tables-wall_sets-check

tables-wall_sets-gen: $(WALL_SETS_GEN) tools/tables/gen_common.py
	@mkdir -p src/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(WALL_SETS_GEN) --dump $(WALL_SETS_DUMP)

# Outputs follow a stamp so a no-op make does not rerun the generator.
$(OUT)/stamps/tables-wall_sets.gen: $(WALL_SETS_GEN) tools/tables/gen_common.py $(WALL_SETS_DUMP) tools/tables/tablegen.py
	@mkdir -p src/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(WALL_SETS_GEN) --dump $(WALL_SETS_DUMP)
	@mkdir -p $(@D) && touch $@

$(WALL_SETS_C) $(WALL_SETS_H) $(WALL_SETS_DUMP_SRC): $(OUT)/stamps/tables-wall_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-wall_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(WALL_SETS_DUMP_BIN): $(WALL_SETS_DUMP_SRC) $(WALL_SETS_C) $(WALL_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(WALL_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_WALL_SETS_TEST): tests/tables_wall_sets_test.c $(WALL_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_wall_sets_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-wall_sets-check: $(WALL_SETS_DUMP_BIN)
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(WALL_SETS_CHECK) \
		--dump $(WALL_SETS_DUMP) --bin $(abspath $(WALL_SETS_DUMP_BIN))
