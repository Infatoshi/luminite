# Player.UpdateImmunity / UpdateDead / KillMe type-B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/immunity.c

PLAYER_UPDATE_IMMUNITY_TEST := $(OUT)/player_update_immunity_test
PLAYER_UPDATE_IMMUNITY_TEST_ASAN := $(OUT)/player_update_immunity_test.asan
PLAYER_UPDATE_IMMUNITY_CONF_DIR := $(TICK_CONF_ROOT)/player-update-immunity
PLAYER_UPDATE_IMMUNITY_CONFS := $(sort $(wildcard $(PLAYER_UPDATE_IMMUNITY_CONF_DIR)/*.conf))

$(PLAYER_UPDATE_IMMUNITY_TEST): tests/player_update_immunity_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_update_immunity_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PLAYER_UPDATE_IMMUNITY_TEST_ASAN): tests/player_update_immunity_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ \
		tests/player_update_immunity_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PLAYER_UPDATE_IMMUNITY_TEST)

.PHONY: tick-accept-player-update-immunity

tick-accept-player-update-immunity: $(TICK_ACCEPT) $(PLAYER_UPDATE_IMMUNITY_TEST)
	$(PLAYER_UPDATE_IMMUNITY_TEST)
	@if [ -z "$(PLAYER_UPDATE_IMMUNITY_CONFS)" ]; then echo "FAIL no player-update-immunity confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_UPDATE_IMMUNITY_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-update-immunity"
