# Main static arrays table generator and dump-equality gate.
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

MAIN_STATIC_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/main_static.jsonl
MAIN_STATIC_MANIFEST ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_world/manifest.json
MAIN_STATIC_GEN := tools/tables/gen_main_static.py
MAIN_STATIC_CHECK := tools/tables/check_main_static.py
MAIN_STATIC_HDR := include/terraria/tables/main_static.h
MAIN_STATIC_SRC := src/tables/main_static.c
MAIN_STATIC_DUMP_SRC := tests/tables_main_static_dump.c
TABLES_MAIN_STATIC_DUMP := $(OUT)/tables_main_static_dump
TABLES_MAIN_STATIC_TEST := $(OUT)/tables_main_static_test

.PHONY: tables-main_static-gen tables-main_static-check

tables-main_static-gen:
	$(UV_PYTHON) -B $(MAIN_STATIC_GEN) \
		--dump $(MAIN_STATIC_DUMP) \
		--manifest $(MAIN_STATIC_MANIFEST) \
		--header $(MAIN_STATIC_HDR) \
		--source $(MAIN_STATIC_SRC) \
		--dump-c $(MAIN_STATIC_DUMP_SRC)

$(OUT)/stamps/tables-main_static.gen: \
		$(MAIN_STATIC_GEN) $(MAIN_STATIC_DUMP) $(MAIN_STATIC_MANIFEST) tools/tables/tablegen.py tools/tables/gen_common.py
	$(UV_PYTHON) -B $(MAIN_STATIC_GEN) \
		--dump $(MAIN_STATIC_DUMP) \
		--manifest $(MAIN_STATIC_MANIFEST) \
		--header $(MAIN_STATIC_HDR) \
		--source $(MAIN_STATIC_SRC) \
		--dump-c $(MAIN_STATIC_DUMP_SRC)
	@mkdir -p $(@D) && touch $@

# Outputs follow the stamp; the generator rewrites a file only when its
# text changes, so an unchanged table does not rebuild its dependents.
$(MAIN_STATIC_HDR) $(MAIN_STATIC_SRC) $(MAIN_STATIC_DUMP_SRC): $(OUT)/stamps/tables-main_static.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-main_static.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

$(TABLES_MAIN_STATIC_DUMP): $(MAIN_STATIC_DUMP_SRC) $(MAIN_STATIC_SRC) $(MAIN_STATIC_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(MAIN_STATIC_DUMP_SRC) $(MAIN_STATIC_SRC)

$(TABLES_MAIN_STATIC_TEST): tests/tables_main_static_test.c $(MAIN_STATIC_SRC) $(MAIN_STATIC_HDR)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_main_static_test.c $(MAIN_STATIC_SRC)

tables-main_static-check: $(TABLES_MAIN_STATIC_DUMP)
	$(UV_PYTHON) -B $(MAIN_STATIC_CHECK) \
		--dump $(MAIN_STATIC_DUMP) \
		--manifest $(MAIN_STATIC_MANIFEST) \
		--bin $(abspath $(TABLES_MAIN_STATIC_DUMP)) \
		--gen $(MAIN_STATIC_GEN)

TABLE_CHECKS += tables-main_static-check
