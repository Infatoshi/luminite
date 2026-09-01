# Type-C prefix table. Included from hellstone/Makefile via
# include $(wildcard tables/*.mk).

PREFIX_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_entities/prefix.jsonl
PREFIX_MANIFEST ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_entities/manifest.json
PREFIX_GEN := tools/tables/gen_prefix.py
PREFIX_SRC := src/tables/prefix.c
PREFIX_HDR := include/terraria/tables/prefix.h
PREFIX_DUMP_BIN := $(OUT)/tables_prefix_dump
TABLES_PREFIX_TEST := $(OUT)/tables_prefix_test
PREFIX_CHECK := tools/tables/check_prefix.py

ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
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

.PHONY: tables-prefix-gen tables-prefix-check

$(PREFIX_SRC) $(PREFIX_HDR): $(PREFIX_GEN) $(PREFIX_DUMP) $(PREFIX_MANIFEST)
	$(UV_PYTHON) -B $(PREFIX_GEN) --dump $(PREFIX_DUMP) --manifest $(PREFIX_MANIFEST) \
		--out-c $(PREFIX_SRC) --out-h $(PREFIX_HDR)

tables-prefix-gen: $(PREFIX_SRC) $(PREFIX_HDR)

$(PREFIX_DUMP_BIN): tests/tables_prefix_dump.c $(PREFIX_SRC) $(PREFIX_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_prefix_dump.c $(PREFIX_SRC) $(WHOLE_LIB) $(LDLIBS)

$(TABLES_PREFIX_TEST): tests/tables_prefix_test.c $(PREFIX_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_prefix_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-prefix-check: $(PREFIX_DUMP_BIN)
	$(UV_PYTHON) -B $(PREFIX_CHECK) --dump $(PREFIX_DUMP) --bin $(PREFIX_DUMP_BIN) --gen $(PREFIX_GEN)

TABLE_CHECKS += tables-prefix-check
