# Shops table generator and dump-equality gate.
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

SHOPS_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/shops.jsonl
SHOPS_MANIFEST ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/manifest.json
SHOPS_GEN := tools/tables/gen_shops.py
SHOPS_CHECK := tools/tables/check_shops.py
SHOPS_HDR := include/terraria/tables/shops.h
SHOPS_SRC := src/tables/shops.c
SHOPS_DUMP_SRC := tests/tables_shops_dump.c
TABLES_SHOPS_DUMP := $(OUT)/tables_shops_dump
TABLES_SHOPS_TEST := $(OUT)/tables_shops_test

.PHONY: tables-shops-gen tables-shops-check

tables-shops-gen:
	$(UV_PYTHON) -B $(SHOPS_GEN) \
		--dump $(SHOPS_DUMP) \
		--manifest $(SHOPS_MANIFEST) \
		--header $(SHOPS_HDR) \
		--source $(SHOPS_SRC) \
		--dump-c $(SHOPS_DUMP_SRC)

$(OUT)/stamps/tables-shops.gen: $(SHOPS_GEN) $(SHOPS_DUMP) $(SHOPS_MANIFEST) tools/tables/tablegen.py tools/tables/gen_common.py
	$(UV_PYTHON) -B $(SHOPS_GEN) \
		--dump $(SHOPS_DUMP) \
		--manifest $(SHOPS_MANIFEST) \
		--header $(SHOPS_HDR) \
		--source $(SHOPS_SRC) \
		--dump-c $(SHOPS_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

# Outputs follow the stamp; the generator rewrites a file only when its
# text changes, so an unchanged table does not rebuild its dependents.
$(SHOPS_HDR) $(SHOPS_SRC) $(SHOPS_DUMP_SRC): $(OUT)/stamps/tables-shops.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-shops.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TABLES_SHOPS_DUMP): $(SHOPS_DUMP_SRC) $(SHOPS_SRC) $(SHOPS_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(SHOPS_DUMP_SRC) $(SHOPS_SRC)

$(TABLES_SHOPS_TEST): tests/tables_shops_test.c $(SHOPS_SRC) $(SHOPS_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_shops_test.c $(SHOPS_SRC)

tables-shops-check: $(TABLES_SHOPS_DUMP) tables-main_static-check
	$(UV_PYTHON) -B $(SHOPS_CHECK) \
		--dump $(SHOPS_DUMP) \
		--manifest $(SHOPS_MANIFEST) \
		--bin $(abspath $(TABLES_SHOPS_DUMP)) \
		--gen $(SHOPS_GEN)

TABLE_CHECKS += tables-shops-check
