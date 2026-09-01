# Type-D fuzz harness. Integrator must add `include fuzz.mk` to hellstone/Makefile.
# Do not edit hellstone/Makefile from this lane.

CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wno-unused-parameter -ffp-contract=off -Iinclude -Werror
OUT ?= ../out/hellstone
LDLIBS ?= -lm
DOTNET ?= /home/infatoshi/dotnet/dotnet
ORACLE_BIN ?= $(abspath ../cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0)
WORLD_B107 ?= /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b107
GROUP ?= numeric
SEED ?= 1
FUZZ_DIR ?= $(OUT)/fuzz
FUZZ_GEN ?= $(OUT)/fuzz_gen
FUZZ_ECHO ?= $(OUT)/fuzz_echo
FUZZ_COMPARE ?= $(OUT)/fuzz_compare
FUZZ_IN ?= $(FUZZ_DIR)/$(GROUP).in.bin
FUZZ_ORACLE_OUT ?= $(FUZZ_DIR)/$(GROUP).oracle.bin
FUZZ_ECHO_OUT ?= $(FUZZ_DIR)/$(GROUP).echo.bin
FUZZ_GEN_CONF ?= $(FUZZ_DIR)/$(GROUP).gen.conf
FUZZ_ORACLE_CONF ?= $(FUZZ_DIR)/$(GROUP).oracle.conf
FUZZ_ECHO_CONF ?= $(FUZZ_DIR)/$(GROUP).echo.conf
FUZZ_COMPARE_CONF ?= $(FUZZ_DIR)/$(GROUP).compare.conf
FUZZ_TMP ?= $(FUZZ_DIR)/tmp

ifeq ($(GROUP),numeric)
COUNT ?= 100000
else
COUNT ?= 256
endif

.PHONY: fuzz-gen fuzz-oracle fuzz-echo fuzz-compare fuzz fuzz-bins

fuzz-bins: $(FUZZ_GEN) $(FUZZ_ECHO) $(FUZZ_COMPARE)

$(FUZZ_GEN): tests/fuzz_gen.c tests/fuzz_format.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/fuzz_gen.c $(LDLIBS)

FUZZ_GROUP_SRCS := $(wildcard src/fuzz/*.c)

$(FUZZ_ECHO): tests/fuzz_echo.c tests/fuzz_format.h tests/fuzz_sha256.h \
		include/terraria/fuzz_groups.h $(FUZZ_GROUP_SRCS) $(LIB)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Itests -o $@ tests/fuzz_echo.c $(FUZZ_GROUP_SRCS) \
		-Wl,--whole-archive $(LIB) -Wl,--no-whole-archive $(LDLIBS)

$(FUZZ_COMPARE): tests/fuzz_compare.c tests/fuzz_format.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ tests/fuzz_compare.c $(LDLIBS)

fuzz-gen: $(FUZZ_GEN)
	@mkdir -p $(FUZZ_DIR)
	@printf 'group = %s\ncount = %s\nseed = %s\noutput = %s\n' \
		'$(GROUP)' '$(COUNT)' '$(SEED)' '$(abspath $(FUZZ_IN))' > $(FUZZ_GEN_CONF)
	$(FUZZ_GEN) --conf $(abspath $(FUZZ_GEN_CONF))

fuzz-oracle:
	@mkdir -p $(FUZZ_DIR) $(FUZZ_TMP)
	@printf 'group = %s\ninput = %s\noutput = %s\n' \
		'$(GROUP)' '$(abspath $(FUZZ_IN))' '$(abspath $(FUZZ_ORACLE_OUT))' > $(FUZZ_ORACLE_CONF)
	@if [ '$(GROUP)' != 'numeric' ]; then \
		printf 'world = %s\n' '$(WORLD_B107)' >> $(FUZZ_ORACLE_CONF); \
	fi
	cd $(ORACLE_BIN) && TMPDIR=$(abspath $(FUZZ_TMP)) MONOMOD_HelperDropPath=$(abspath $(FUZZ_TMP)) \
		$(DOTNET) tModLoader.dll --luminite-fuzz --conf $(abspath $(FUZZ_ORACLE_CONF)) \
		--output $(abspath $(FUZZ_ORACLE_OUT))

fuzz-echo: $(FUZZ_ECHO)
	@mkdir -p $(FUZZ_DIR)
	@printf 'group = %s\ninput = %s\noutput = %s\n' \
		'$(GROUP)' '$(abspath $(FUZZ_IN))' '$(abspath $(FUZZ_ECHO_OUT))' > $(FUZZ_ECHO_CONF)
	@if [ '$(GROUP)' != 'numeric' ]; then \
		printf 'world = %s\n' '$(WORLD_B107)' >> $(FUZZ_ECHO_CONF); \
	fi
	$(FUZZ_ECHO) --conf $(abspath $(FUZZ_ECHO_CONF))

fuzz-compare: $(FUZZ_COMPARE)
	@printf 'expected = %s\nactual = %s\ninput = %s\n' \
		'$(abspath $(FUZZ_ORACLE_OUT))' '$(abspath $(FUZZ_ECHO_OUT))' \
		'$(abspath $(FUZZ_IN))' > $(FUZZ_COMPARE_CONF)
	$(FUZZ_COMPARE) --conf $(abspath $(FUZZ_COMPARE_CONF))

fuzz: fuzz-gen fuzz-oracle fuzz-echo fuzz-compare
