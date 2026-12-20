# Player.ResetEffects type-B gate. Included from tick.mk.

TICK_DRIVER_LINK += sim/player/reset_effects.c

PLAYER_RESET_EFFECTS_TEST := $(OUT)/player_reset_effects_test
PLAYER_RESET_EFFECTS_TEST_ASAN := $(OUT)/player_reset_effects_test.asan
PLAYER_RESET_EFFECTS_CONF_DIR := $(TICK_CONF_ROOT)/player-reset-effects
PLAYER_RESET_EFFECTS_CONFS := $(sort $(wildcard $(PLAYER_RESET_EFFECTS_CONF_DIR)/*.conf))

$(PLAYER_RESET_EFFECTS_TEST): tests/player_reset_effects_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_reset_effects_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PLAYER_RESET_EFFECTS_TEST_ASAN): tests/player_reset_effects_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ \
		tests/player_reset_effects_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PLAYER_RESET_EFFECTS_TEST)

.PHONY: tick-accept-player-reset-effects

tick-accept-player-reset-effects: $(TICK_ACCEPT) $(PLAYER_RESET_EFFECTS_TEST)
	$(PLAYER_RESET_EFFECTS_TEST)
	@if [ -z "$(PLAYER_RESET_EFFECTS_CONFS)" ]; then echo "FAIL no player-reset-effects confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_RESET_EFFECTS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-reset-effects"
