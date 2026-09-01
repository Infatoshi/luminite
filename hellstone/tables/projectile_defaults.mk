# Projectile defaults table (type C). Generated C is committed.

PROJ_DEF_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_entities/projectile_defaults.jsonl
PROJ_DEF_GEN := tools/tables/gen_projectile_defaults.py
PROJ_DEF_CHECK := tools/tables/check_projectile_defaults.py
PROJ_DEF_SRC := src/tables/projectile_defaults.c
PROJ_DEF_HDR := include/terraria/tables/projectile_defaults.h
PROJ_DEF_DUMP_C := tests/tables_projectile_defaults_dump.c
PROJ_DEF_DUMP_BIN := $(OUT)/tables_projectile_defaults_dump
TABLES_PROJECTILE_DEFAULTS_TEST := $(OUT)/tables_projectile_defaults_test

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
ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
endif
ifeq ($(origin LIB),undefined)
LIB := $(OUT)/libhellstone.a
endif
ifeq ($(origin WHOLE_LIB),undefined)
WHOLE_LIB := -Wl,--whole-archive $(LIB) -Wl,--no-whole-archive
endif

.PHONY: tables-projectile_defaults-gen tables-projectile_defaults-check

tables-projectile_defaults-gen: $(PROJ_DEF_GEN) $(PROJ_DEF_DUMP)
	$(UV_PYTHON) -B $(PROJ_DEF_GEN)

$(PROJ_DEF_DUMP_BIN): $(PROJ_DEF_DUMP_C) $(PROJ_DEF_SRC) $(PROJ_DEF_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ $(PROJ_DEF_DUMP_C) \
		$(WHOLE_LIB) $(LDLIBS)

$(TABLES_PROJECTILE_DEFAULTS_TEST): tests/tables_projectile_defaults_test.c $(PROJ_DEF_HDR) $(LIB)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/tables_projectile_defaults_test.c \
		$(WHOLE_LIB) $(LDLIBS)

tables-projectile_defaults-check: $(PROJ_DEF_DUMP_BIN)
	$(UV_PYTHON) -B $(PROJ_DEF_CHECK) --dump $(PROJ_DEF_DUMP) \
		--bin $(abspath $(PROJ_DEF_DUMP_BIN))

TABLE_CHECKS += tables-projectile_defaults-check
