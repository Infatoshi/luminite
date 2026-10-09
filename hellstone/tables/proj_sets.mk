# ProjectileID.Sets plus Main.proj* per-id tables.
# Included from hellstone/Makefile via `include $(wildcard tables/*.mk)`.

PROJ_SETS_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/proj_sets.jsonl
PROJ_SETS_GEN := tools/tables/gen_proj_sets.py
PROJ_SETS_CHECK := tools/tables/check_proj_sets.py
PROJ_SETS_C := src/tables/proj_sets.c
PROJ_SETS_H := include/terraria/tables/proj_sets.h
PROJ_SETS_DUMP_SRC := tests/tables_proj_sets_dump.c
PROJ_SETS_DUMP_BIN := $(OUT)/tables_proj_sets_dump
TABLES_PROJ_SETS_TEST := $(OUT)/tables_proj_sets_test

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

.PHONY: tables-proj_sets-gen tables-proj_sets-check

TABLE_CHECKS += tables-proj_sets-check

tables-proj_sets-gen: $(PROJ_SETS_GEN) tools/tables/gen_common.py
	@mkdir -p src/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(PROJ_SETS_GEN) --dump $(PROJ_SETS_DUMP)

# Outputs follow a stamp so a no-op make does not rerun the generator.
$(OUT)/stamps/tables-proj_sets.gen: $(PROJ_SETS_GEN) tools/tables/gen_common.py $(PROJ_SETS_DUMP) tools/tables/tablegen.py
	@mkdir -p src/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(PROJ_SETS_GEN) --dump $(PROJ_SETS_DUMP)
	@mkdir -p $(@D) && touch $@

$(PROJ_SETS_C) $(PROJ_SETS_H) $(PROJ_SETS_DUMP_SRC): $(OUT)/stamps/tables-proj_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-proj_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(PROJ_SETS_DUMP_BIN): $(PROJ_SETS_DUMP_SRC) $(PROJ_SETS_C) $(PROJ_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(PROJ_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_PROJ_SETS_TEST): tests/tables_proj_sets_test.c $(PROJ_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_proj_sets_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-proj_sets-check: $(PROJ_SETS_DUMP_BIN)
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(PROJ_SETS_CHECK) \
		--dump $(PROJ_SETS_DUMP) --bin $(abspath $(PROJ_SETS_DUMP_BIN))
