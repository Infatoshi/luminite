# Format-3 tick checkpoint codec. Included by hellstone/Makefile.
# Do not edit hellstone/Makefile from this lane.

TICK_SCHEMA_JSON ?= /home/infatoshi/dev/luminite/out/cs/tick/schema-v3/luminite-tick.schema.json
TICK_PACKED ?= /home/infatoshi/dev/luminite/out/cs/tick/selftest-tick_codec/a/sections
TICK_FIXTURES ?= /home/infatoshi/dev/luminite/out/cs/tick/selftest-tick_codec
TICK_GEN := src/tick/gen_tick_schema_inc.py
TICK_SCHEMA_INC := src/tick/tick_schema_header.inc src/tick/tick_schema_fields.inc \
	src/tick/tick_schema_layouts.inc
TICK_SRCS := src/tick/tick_schema.c src/tick/tick_checkpoint.c
TICK_CHECKPOINT_TEST := $(OUT)/tick_checkpoint_test
TICK_CHECKPOINT_REWRITE := $(OUT)/tick_checkpoint_rewrite
TICK_CHECKPOINT_REWRITE_ASAN := $(OUT)/tick_checkpoint_rewrite.asan
TICK_REWRITE_OUT := $(OUT)/tick-rewrite
UV_PYTHON ?= uv run --no-project python

TICK_LINK_SRCS := $(TICK_SRCS) src/checkpoint/checkpoint.c src/world/world.c \
	src/unified_random/unified_random.c src/random/random.c

.PHONY: tick-schema tick-schema-check tick-rewrite-check

tick-schema:
	@mkdir -p $(OUT)/tick-schema-a $(OUT)/tick-schema-b
	$(UV_PYTHON) $(TICK_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-schema-a $(TICK_PACKED)
	$(UV_PYTHON) $(TICK_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-schema-b $(TICK_PACKED)
	@for f in tick_schema_header.inc tick_schema_fields.inc tick_schema_layouts.inc; do \
		cmp -s $(OUT)/tick-schema-a/$$f $(OUT)/tick-schema-b/$$f || { echo "FAIL tick-schema $$f not byte-identical"; exit 1; }; \
		cp $(OUT)/tick-schema-a/$$f src/tick/$$f; \
	done
	$(UV_PYTHON) $(TICK_GEN) selftest $(TICK_SCHEMA_JSON) $(TICK_PACKED)
	@echo "PASS tick-schema byte-identical regenerate"

tick-schema-check:
	@mkdir -p $(OUT)/tick-schema-check-a $(OUT)/tick-schema-check-b
	$(UV_PYTHON) $(TICK_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-schema-check-a $(TICK_PACKED)
	$(UV_PYTHON) $(TICK_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-schema-check-b $(TICK_PACKED)
	@for f in tick_schema_header.inc tick_schema_fields.inc tick_schema_layouts.inc; do \
		cmp -s $(OUT)/tick-schema-check-a/$$f $(OUT)/tick-schema-check-b/$$f || { echo "FAIL tick-schema-check $$f not byte-identical"; exit 1; }; \
		cmp -s $(OUT)/tick-schema-check-a/$$f src/tick/$$f || { echo "FAIL tick-schema-check stale src/tick/$$f; run make tick-schema"; exit 1; }; \
	done
	$(UV_PYTHON) $(TICK_GEN) selftest $(TICK_SCHEMA_JSON) $(TICK_PACKED)
	@echo "PASS tick-schema-check generated files current"

$(TICK_CHECKPOINT_TEST): tests/tick_checkpoint_test.c $(TICK_LINK_SRCS) \
		include/terraria/tick_checkpoint.h $(TICK_SCHEMA_INC) \
		src/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Isrc/tick -o $@ tests/tick_checkpoint_test.c $(TICK_LINK_SRCS) $(LDLIBS)

$(TICK_CHECKPOINT_REWRITE): tests/tick_checkpoint_rewrite.c $(TICK_LINK_SRCS) \
		include/terraria/tick_checkpoint.h $(TICK_SCHEMA_INC) \
		src/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Isrc/tick -o $@ tests/tick_checkpoint_rewrite.c $(TICK_LINK_SRCS) $(LDLIBS)

$(TICK_CHECKPOINT_REWRITE_ASAN): tests/tick_checkpoint_rewrite.c $(TICK_LINK_SRCS) \
		include/terraria/tick_checkpoint.h $(TICK_SCHEMA_INC) \
		src/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Isrc/tick -o $@ tests/tick_checkpoint_rewrite.c $(TICK_LINK_SRCS) $(LDLIBS)

test-build: $(TICK_CHECKPOINT_TEST)

all: tick-schema-check

tick-rewrite-check: tick-schema-check $(TICK_CHECKPOINT_TEST) $(TICK_CHECKPOINT_REWRITE) \
		$(TICK_CHECKPOINT_REWRITE_ASAN)
	$(TICK_CHECKPOINT_TEST)
	@rm -rf $(TICK_REWRITE_OUT)
	@mkdir -p $(TICK_REWRITE_OUT)
	$(TICK_CHECKPOINT_REWRITE) --out $(TICK_REWRITE_OUT)/plain
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(TICK_CHECKPOINT_REWRITE_ASAN) --out $(TICK_REWRITE_OUT)/asan
	@echo "PASS tick-rewrite-check"
