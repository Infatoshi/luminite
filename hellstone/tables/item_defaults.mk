# Item defaults table (type C). Generated C, dump printer, digest check.
# hellstone/Makefile already has `include $(wildcard tables/*.mk)`.

ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
endif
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
ifeq ($(origin LDLIBS),undefined)
LDLIBS := -lm
endif
ifeq ($(origin WHOLE_LIB),undefined)
WHOLE_LIB := -Wl,--whole-archive $(LIB) -Wl,--no-whole-archive
endif

ITEM_DEFAULTS_JSONL ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_entities/item_defaults.jsonl
ITEM_DEFAULTS_GEN := tools/tables/gen_item_defaults.py
ITEM_DEFAULTS_CHECK := tools/tables/check_item_defaults.py
ITEM_DEFAULTS_SRC := src/tables/item_defaults.c
ITEM_DEFAULTS_HDR := include/terraria/tables/item_defaults.h
ITEM_DEFAULTS_DUMP_SRC := tests/tables_item_defaults_dump.c
ITEM_DEFAULTS_DUMP_BIN := $(OUT)/tables_item_defaults_dump
ITEM_DEFAULTS_TEST_SRC := tests/tables_item_defaults_test.c
ITEM_DEFAULTS_TEST_BIN := $(OUT)/tables_item_defaults_test

.PHONY: tables-item_defaults-gen tables-item_defaults-check tables-item_defaults-test

tables-item_defaults-gen: $(ITEM_DEFAULTS_SRC) $(ITEM_DEFAULTS_HDR)

$(OUT)/stamps/tables-item_defaults.gen: $(ITEM_DEFAULTS_GEN) $(ITEM_DEFAULTS_JSONL) tools/tables/tablegen.py tools/tables/gen_common.py
	@mkdir -p src/tables include/terraria/tables
	$(UV_PYTHON) -B $(ITEM_DEFAULTS_GEN) \
		--dump $(ITEM_DEFAULTS_JSONL) \
		--src $(ITEM_DEFAULTS_SRC) \
		--hdr $(ITEM_DEFAULTS_HDR) \
		--dump-src $(ITEM_DEFAULTS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

# Outputs follow the stamp, so a sync that resets their mtimes does not
# rerun the generator and rebuild every object that includes the header.
$(ITEM_DEFAULTS_SRC) $(ITEM_DEFAULTS_HDR): $(OUT)/stamps/tables-item_defaults.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-item_defaults.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(ITEM_DEFAULTS_DUMP_BIN): $(ITEM_DEFAULTS_DUMP_SRC) $(ITEM_DEFAULTS_SRC) $(ITEM_DEFAULTS_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(ITEM_DEFAULTS_DUMP_SRC) $(WHOLE_LIB) $(LDLIBS)

$(ITEM_DEFAULTS_TEST_BIN): $(ITEM_DEFAULTS_TEST_SRC) $(ITEM_DEFAULTS_SRC) $(ITEM_DEFAULTS_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(ITEM_DEFAULTS_TEST_SRC) $(ITEM_DEFAULTS_SRC)

tables-item_defaults-check: $(ITEM_DEFAULTS_DUMP_BIN)
	$(UV_PYTHON) -B $(ITEM_DEFAULTS_CHECK) \
		--dump $(ITEM_DEFAULTS_JSONL) \
		--bin $(abspath $(ITEM_DEFAULTS_DUMP_BIN)) \
		--gen $(ITEM_DEFAULTS_GEN) \
		--hdr $(ITEM_DEFAULTS_HDR)

tables-item_defaults-test: $(ITEM_DEFAULTS_TEST_BIN)
	$(ITEM_DEFAULTS_TEST_BIN)

TABLE_CHECKS += tables-item_defaults-check
