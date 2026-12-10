# Player helper tables and focused unit test.
# Does not prove type D parity. The stream gate is `make fuzz GROUP=player_helper`.

PLAYER_HELPER_TABLES_TOOL := $(OUT)/gen_player_helper
PLAYER_HELPER_TABLES_INC := sim/sim/player_helper_tables.inc
PLAYER_HELPER_TEST := $(OUT)/player_helper_test
PLAYER_HELPER_TEST_SAN := $(OUT)/player_helper_test-asan

.PHONY: player-helper-tables player-helper-test

player-helper-tables: $(PLAYER_HELPER_TABLES_TOOL)
	$(PLAYER_HELPER_TABLES_TOOL) 		--items $(LUMINITE_ROOT)/out/cs/tables/dump_entities/item_defaults.jsonl 		--sets $(LUMINITE_ROOT)/out/cs/tables/dump_world/item_sets.jsonl 		--ammo $(LUMINITE_ROOT)/oracle/decompiled/src/tModLoader/Terraria/ID/AmmoID.cs 		--ammo-tml $(LUMINITE_ROOT)/oracle/decompiled/src/tModLoader/Terraria/ID/AmmoID.TML.cs 		--out $(PLAYER_HELPER_TABLES_INC)

$(PLAYER_HELPER_TEST): tests/player_helper_test.c sim/sim/player_helper.c \
		sim/numeric/numeric.c include/terraria/player_helper.h \
		include/terraria/numeric.h $(PLAYER_HELPER_TABLES_INC)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(CFLAGS) -o $@ tests/player_helper_test.c \
		sim/sim/player_helper.c sim/numeric/numeric.c $(LDLIBS)

$(PLAYER_HELPER_TEST_SAN): tests/player_helper_test.c sim/sim/player_helper.c \
		sim/numeric/numeric.c include/terraria/player_helper.h \
		include/terraria/numeric.h $(PLAYER_HELPER_TABLES_INC)
	@mkdir -p $(OUT)
	$(COMPILE_CC) $(SAN_CFLAGS) -o $@ tests/player_helper_test.c \
		sim/sim/player_helper.c sim/numeric/numeric.c $(LDLIBS)

player-helper-test: $(PLAYER_HELPER_TEST) $(PLAYER_HELPER_TEST_SAN)
	$(PLAYER_HELPER_TEST)
	ASAN_OPTIONS=detect_leaks=1 $(PLAYER_HELPER_TEST_SAN)
