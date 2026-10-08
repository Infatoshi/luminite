# Type-C buff table. Included from hellstone/Makefile via
# include $(wildcard tables/*.mk).

BUFF_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_entities/buff.jsonl
BUFF_MANIFEST ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_entities/manifest.json
BUFF_GEN := tools/tables/gen_buff.py
BUFF_SRC := src/tables/buff.c
BUFF_HDR := include/terraria/tables/buff.h
BUFF_DUMP_BIN := $(OUT)/tables_buff_dump
TABLES_BUFF_TEST := $(OUT)/tables_buff_test
BUFF_CHECK := tools/tables/check_buff.py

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

.PHONY: tables-buff-gen tables-buff-check

$(OUT)/stamps/tables-buff.gen: $(BUFF_GEN) $(BUFF_DUMP) $(BUFF_MANIFEST) tools/tables/tablegen.py tools/tables/gen_common.py
	$(UV_PYTHON) -B $(BUFF_GEN) --dump $(BUFF_DUMP) --manifest $(BUFF_MANIFEST) \
		--out-c $(BUFF_SRC) --out-h $(BUFF_HDR)
	@mkdir -p $(@D) && touch $@

# Outputs follow the stamp; the generator rewrites a file only when its
# text changes, so an unchanged table does not rebuild its dependents.
$(BUFF_SRC) $(BUFF_HDR): $(OUT)/stamps/tables-buff.gen
	@test -f $@ || { rm -f $(OUT)/stamps/tables-buff.gen; echo "FAIL $@ missing; rerun make"; exit 1; }

tables-buff-gen: $(BUFF_SRC) $(BUFF_HDR)

$(BUFF_DUMP_BIN): tests/tables_buff_dump.c $(BUFF_SRC) $(BUFF_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_buff_dump.c $(WHOLE_LIB) $(LDLIBS)

$(TABLES_BUFF_TEST): tests/tables_buff_test.c $(BUFF_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_buff_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-buff-check: $(BUFF_DUMP_BIN)
	$(UV_PYTHON) -B $(BUFF_CHECK) --dump $(BUFF_DUMP) --bin $(BUFF_DUMP_BIN) --gen $(BUFF_GEN)

TABLE_CHECKS += tables-buff-check
