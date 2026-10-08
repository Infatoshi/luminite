# NPC drops table generator and dump-equality gate.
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

NPC_DROPS_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/npc_drops.jsonl
NPC_DROPS_MANIFEST ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/manifest.json
NPC_DROPS_GEN := tools/tables/gen_npc_drops.py
NPC_DROPS_CHECK := tools/tables/check_npc_drops.py
NPC_DROPS_HDR := include/terraria/tables/npc_drops.h
NPC_DROPS_SRC := src/tables/npc_drops.c
TABLES_NPC_DROPS_DUMP := $(OUT)/tables_npc_drops_dump
TABLES_NPC_DROPS_TEST := $(OUT)/tables_npc_drops_test

.PHONY: tables-npc_drops-gen tables-npc_drops-check

tables-npc_drops-gen:
	$(UV_PYTHON) -B $(NPC_DROPS_GEN) \
		--dump $(NPC_DROPS_DUMP) \
		--manifest $(NPC_DROPS_MANIFEST) \
		--header $(NPC_DROPS_HDR) \
		--source $(NPC_DROPS_SRC)

$(OUT)/stamps/tables-npc_drops.gen: $(NPC_DROPS_GEN) $(NPC_DROPS_DUMP) $(NPC_DROPS_MANIFEST) tools/tables/tablegen.py tools/tables/gen_common.py
	$(UV_PYTHON) -B $(NPC_DROPS_GEN) \
		--dump $(NPC_DROPS_DUMP) \
		--manifest $(NPC_DROPS_MANIFEST) \
		--header $(NPC_DROPS_HDR) \
		--source $(NPC_DROPS_SRC)
	@mkdir -p $(@D) && touch $@

# Outputs follow the stamp; the generator rewrites a file only when its
# text changes, so an unchanged table does not rebuild its dependents.
$(NPC_DROPS_HDR) $(NPC_DROPS_SRC): $(OUT)/stamps/tables-npc_drops.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-npc_drops.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TABLES_NPC_DROPS_DUMP): tests/tables_npc_drops_dump.c $(NPC_DROPS_SRC) $(NPC_DROPS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_npc_drops_dump.c \
		$(WHOLE_LIB) $(LDLIBS)

$(TABLES_NPC_DROPS_TEST): tests/tables_npc_drops_test.c $(NPC_DROPS_SRC) $(NPC_DROPS_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_npc_drops_test.c $(NPC_DROPS_SRC)

tables-npc_drops-check: $(TABLES_NPC_DROPS_DUMP)
	$(UV_PYTHON) -B $(NPC_DROPS_CHECK) \
		--dump $(NPC_DROPS_DUMP) \
		--manifest $(NPC_DROPS_MANIFEST) \
		--bin $(abspath $(TABLES_NPC_DROPS_DUMP)) \
		--gen $(NPC_DROPS_GEN)

TABLE_CHECKS += tables-npc_drops-check
