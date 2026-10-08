# NPCID.Sets plus Main.npc* per-id tables.
# Included from hellstone/Makefile via `include $(wildcard tables/*.mk)`.

NPC_SETS_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/npc_sets.jsonl
NPC_SETS_GEN := tools/tables/gen_npc_sets.py
NPC_SETS_CHECK := tools/tables/check_npc_sets.py
NPC_SETS_C := src/tables/npc_sets.c
NPC_SETS_H := include/terraria/tables/npc_sets.h
NPC_SETS_DUMP_SRC := tests/tables_npc_sets_dump.c
NPC_SETS_DUMP_BIN := $(OUT)/tables_npc_sets_dump
TABLES_NPC_SETS_TEST := $(OUT)/tables_npc_sets_test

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

.PHONY: tables-npc_sets-gen tables-npc_sets-check

TABLE_CHECKS += tables-npc_sets-check

tables-npc_sets-gen: $(NPC_SETS_GEN) tools/tables/gen_common.py
	@mkdir -p src/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(NPC_SETS_GEN) --dump $(NPC_SETS_DUMP)

# Outputs follow a stamp so a no-op make does not rerun the generator.
$(OUT)/stamps/tables-npc_sets.gen: $(NPC_SETS_GEN) tools/tables/gen_common.py $(NPC_SETS_DUMP) tools/tables/tablegen.py
	@mkdir -p src/tables include/terraria/tables
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(NPC_SETS_GEN) --dump $(NPC_SETS_DUMP)
	@mkdir -p $(@D) && touch $@

$(NPC_SETS_C) $(NPC_SETS_H) $(NPC_SETS_DUMP_SRC): $(OUT)/stamps/tables-npc_sets.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-npc_sets.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(NPC_SETS_DUMP_BIN): $(NPC_SETS_DUMP_SRC) $(NPC_SETS_C) $(NPC_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(NPC_SETS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_NPC_SETS_TEST): tests/tables_npc_sets_test.c $(NPC_SETS_H) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_npc_sets_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-npc_sets-check: $(NPC_SETS_DUMP_BIN)
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(NPC_SETS_CHECK) \
		--dump $(NPC_SETS_DUMP) --bin $(abspath $(NPC_SETS_DUMP_BIN))
