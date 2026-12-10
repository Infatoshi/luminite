# Type-C buff table. Included from hellstone/Makefile via
# include $(wildcard tables/*.mk).

BUFF_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_entities/buff.jsonl
BUFF_MANIFEST ?= $(LUMINITE_ROOT)/out/cs/tables/dump_entities/manifest.json
BUFF_SRC := sim/tables/buff.c
BUFF_HDR := include/terraria/tables/buff.h
BUFF_DUMP_BIN := $(OUT)/tables_buff_dump
TABLES_BUFF_TEST := $(OUT)/tables_buff_test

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
OUT := ../out/csrc
endif
ifeq ($(origin LDLIBS),undefined)
LDLIBS := -lm
endif
ifeq ($(origin WHOLE_LIB),undefined)
WHOLE_LIB := -Wl,--whole-archive $(LIB) -Wl,--no-whole-archive
endif

.PHONY: tables-buff-gen tables-buff-check

$(OUT)/stamps/tables-buff.gen: $(GEN_TBP) $(wildcard $(BUFF_DUMP)) $(BUFF_MANIFEST)
	$(GEN_TBP) buff --dump $(BUFF_DUMP) --manifest $(BUFF_MANIFEST) \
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

tables-buff-check: $(BUFF_DUMP_BIN) $(GENTABLE)
	$(GENTABLE) --table buff --dump $(BUFF_DUMP) --check-bin $(abspath $(BUFF_DUMP_BIN))

TABLE_CHECKS += tables-buff-check
