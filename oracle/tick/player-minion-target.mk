# Player.UpdateMinionTarget, UpdateProjectileCaches, pet/minion UpdateBuffs arms.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/minions.c

PLAYER_MINION_TARGET_TEST := $(OUT)/player_minion_target_test
PLAYER_MINION_TARGET_CONF_DIR := $(TICK_CONF_ROOT)/player-minion-target
PLAYER_MINION_TARGET_CONFS := $(sort $(wildcard $(PLAYER_MINION_TARGET_CONF_DIR)/*.conf))

$(PLAYER_MINION_TARGET_TEST): tests/player_minion_target_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_minion_target_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_MINION_TARGET_TEST)

.PHONY: tick-accept-player-minion-target

tick-accept-player-minion-target: $(TICK_ACCEPT) $(PLAYER_MINION_TARGET_TEST)
	$(PLAYER_MINION_TARGET_TEST)
	@if [ -z "$(PLAYER_MINION_TARGET_CONFS)" ]; then echo "FAIL no player-minion-target confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_MINION_TARGET_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-minion-target"
