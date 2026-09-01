# NPC helper UsesNewTargetting table and focused unit test.
# Does not prove type D parity. The stream gate is `make fuzz GROUP=npc_helper`.

NPC_HELPER_SETS_GEN := src/sim/gen_npc_helper_sets.py
NPC_HELPER_SETS_INC := src/sim/npc_helper_sets.inc
NPC_HELPER_TEST := $(OUT)/npc_helper_test
NPC_HELPER_TEST_SAN := $(OUT)/npc_helper_test-asan
NPC_HELPER_DUMP := /home/infatoshi/dev/luminite/out/cs/tables/dump_world/npc_sets.jsonl

.PHONY: npc-helper-sets npc-helper-test

npc-helper-sets:
	$(UV_PYTHON) $(NPC_HELPER_SETS_GEN) --dump $(NPC_HELPER_DUMP) --out $(NPC_HELPER_SETS_INC)

$(NPC_HELPER_TEST): tests/npc_helper_test.c src/sim/npc_helper.c src/sim/sim.c \
		src/numeric/numeric.c src/unified_random/unified_random.c \
		src/random/random.c include/terraria/npc_helper.h include/terraria/sim.h \
		$(NPC_HELPER_SETS_INC)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/npc_helper_test.c src/sim/npc_helper.c \
		src/sim/sim.c src/numeric/numeric.c src/unified_random/unified_random.c \
		src/random/random.c $(LDLIBS)

$(NPC_HELPER_TEST_SAN): tests/npc_helper_test.c src/sim/npc_helper.c src/sim/sim.c \
		src/numeric/numeric.c src/unified_random/unified_random.c \
		src/random/random.c include/terraria/npc_helper.h include/terraria/sim.h \
		$(NPC_HELPER_SETS_INC)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(SAN_CFLAGS) -o $@ tests/npc_helper_test.c src/sim/npc_helper.c \
		src/sim/sim.c src/numeric/numeric.c src/unified_random/unified_random.c \
		src/random/random.c $(LDLIBS)

npc-helper-test: $(NPC_HELPER_TEST) $(NPC_HELPER_TEST_SAN)
	$(NPC_HELPER_TEST)
	ASAN_OPTIONS=detect_leaks=1 $(NPC_HELPER_TEST_SAN)
