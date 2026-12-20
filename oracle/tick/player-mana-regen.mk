# Player.UpdateManaRegen type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PLAYER_MANA_REGEN_TEST := $(OUT)/player_mana_regen_test
PLAYER_MANA_REGEN_TEST_ASAN := $(OUT)/player_mana_regen_test.asan
PLAYER_MANA_REGEN_CONF_DIR := $(TICK_CONF_ROOT)/player-mana-regen
PLAYER_MANA_REGEN_CONFS := $(sort $(wildcard $(PLAYER_MANA_REGEN_CONF_DIR)/*.conf))

$(PLAYER_MANA_REGEN_TEST): tests/player_mana_regen_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_mana_regen_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PLAYER_MANA_REGEN_TEST_ASAN): tests/player_mana_regen_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ \
		tests/player_mana_regen_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PLAYER_MANA_REGEN_TEST)

.PHONY: tick-accept-player-mana-regen

tick-accept-player-mana-regen: $(TICK_ACCEPT) $(PLAYER_MANA_REGEN_TEST)
	$(PLAYER_MANA_REGEN_TEST)
	@if [ -z "$(PLAYER_MANA_REGEN_CONFS)" ]; then echo "FAIL no player-mana-regen confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_MANA_REGEN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-mana-regen"
