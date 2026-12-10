# NPC helper UsesNewTargetting table and focused unit test.
# Does not prove type D parity. The stream gate is `make fuzz GROUP=npc_helper`.

NPC_HELPER_SETS_TOOL := $(OUT)/gen_npc_helper
NPC_HELPER_SETS_INC := sim/sim/npc_helper_sets.inc
NPC_HELPER_TEST := $(OUT)/npc_helper_test
NPC_HELPER_TEST_SAN := $(OUT)/npc_helper_test-asan
NPC_HELPER_DUMP := $(LUMINITE_ROOT)/out/cs/tables/dump_world/npc_sets.jsonl

.PHONY: npc-helper-sets npc-helper-test

npc-helper-sets: $(NPC_HELPER_SETS_TOOL)
	$(NPC_HELPER_SETS_TOOL) --dump $(NPC_HELPER_DUMP) --out $(NPC_HELPER_SETS_INC)

$(NPC_HELPER_TEST): tests/npc_helper_test.c sim/sim/npc_helper.c sim/sim/sim.c \
		sim/numeric/numeric.c sim/unified_random/unified_random.c \
		sim/random/random.c include/terraria/npc_helper.h include/terraria/sim.h \
		$(NPC_HELPER_SETS_INC)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/npc_helper_test.c sim/sim/npc_helper.c \
		sim/sim/sim.c sim/numeric/numeric.c sim/unified_random/unified_random.c \
		sim/random/random.c $(LDLIBS)

$(NPC_HELPER_TEST_SAN): tests/npc_helper_test.c sim/sim/npc_helper.c sim/sim/sim.c \
		sim/numeric/numeric.c sim/unified_random/unified_random.c \
		sim/random/random.c include/terraria/npc_helper.h include/terraria/sim.h \
		$(NPC_HELPER_SETS_INC)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(SAN_CFLAGS) -o $@ tests/npc_helper_test.c sim/sim/npc_helper.c \
		sim/sim/sim.c sim/numeric/numeric.c sim/unified_random/unified_random.c \
		sim/random/random.c $(LDLIBS)

npc-helper-test: $(NPC_HELPER_TEST) $(NPC_HELPER_TEST_SAN)
	$(NPC_HELPER_TEST)
	ASAN_OPTIONS=detect_leaks=1 $(NPC_HELPER_TEST_SAN)
