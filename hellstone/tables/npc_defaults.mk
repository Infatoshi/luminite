# NPC defaults table (type C). Generated from the oracle SetDefaults dump.
# Do not hand-edit src/tables/npc_defaults.c or include/terraria/tables/npc_defaults.h.

NPC_DEFAULTS_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_entities/npc_defaults.jsonl
NPC_DEFAULTS_MANIFEST ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_entities/manifest.json
NPC_DEFAULTS_GEN := tools/tables/gen_npc_defaults.py
NPC_DEFAULTS_CHECK := tools/tables/check_npc_defaults.py
NPC_DEFAULTS_SRC := src/tables/npc_defaults.c
NPC_DEFAULTS_HDR := include/terraria/tables/npc_defaults.h
NPC_DEFAULTS_DUMP_C := tests/tables_npc_defaults_dump.c
NPC_DEFAULTS_DUMP_BIN := $(OUT)/tables_npc_defaults_dump
TABLES_NPC_DEFAULTS_TEST := $(OUT)/tables_npc_defaults_test

ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
endif
ifeq ($(origin CC),undefined)
CC ?= cc
endif
ifeq ($(origin COMPILE_CC),undefined)
COMPILE_CC := $(CC)
endif
ifeq ($(origin CFLAGS),undefined)
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wno-unused-parameter -ffp-contract=off -Iinclude -Werror
endif
ifeq ($(origin OUT),undefined)
OUT := ../out/hellstone
endif
ifeq ($(origin LDLIBS),undefined)
LDLIBS := -lm
endif
ifeq ($(origin WHOLE_LIB),undefined)
WHOLE_LIB := -Wl,--whole-archive $(LIB) -Wl,--no-whole-archive
endif

.PHONY: tables-npc_defaults-gen tables-npc_defaults-check

tables-npc_defaults-gen:
	@mkdir -p src/tables include/terraria/tables
	$(UV_PYTHON) $(NPC_DEFAULTS_GEN) \
		--dump $(NPC_DEFAULTS_DUMP) \
		--manifest $(NPC_DEFAULTS_MANIFEST) \
		--src--hdr $(NPC_DEFAULTS_HDR) \
		--dump-c $(NPC_DEFAULTS_DUMP_C)

$(NPC_DEFAULTS_DUMP_BIN): $(NPC_DEFAULTS_DUMP_C) $(NPC_DEFAULTS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(NPC_DEFAULTS_DUMP_C) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_NPC_DEFAULTS_TEST): tests/tables_npc_defaults_test.c $(NPC_DEFAULTS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_npc_defaults_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-npc_defaults-check: $(NPC_DEFAULTS_DUMP_BIN)
	$(UV_PYTHON) $(NPC_DEFAULTS_CHECK) \
		--dump $(NPC_DEFAULTS_DUMP) \
		--bin $(abspath $(NPC_DEFAULTS_DUMP_BIN)) \
		--gen $(NPC_DEFAULTS_GEN)

TABLE_CHECKS += tables-npc_defaults-check
