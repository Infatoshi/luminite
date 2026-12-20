# Player.UpdateDyes / UpdateVisibleAccessories / ResetVisibleAccessories.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/dyes.c

PLAYER_UPDATE_DYES_TEST := $(OUT)/player_update_dyes_test
PLAYER_UPDATE_DYES_CONF_DIR := $(TICK_CONF_ROOT)/player-update-dyes
PLAYER_UPDATE_DYES_CONFS := $(sort $(wildcard $(PLAYER_UPDATE_DYES_CONF_DIR)/*.conf))

$(PLAYER_UPDATE_DYES_TEST): tests/player_update_dyes_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_update_dyes_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_UPDATE_DYES_TEST)

.PHONY: tick-accept-player-update-dyes

tick-accept-player-update-dyes: $(TICK_ACCEPT) $(PLAYER_UPDATE_DYES_TEST)
	$(PLAYER_UPDATE_DYES_TEST)
	@if [ -z "$(PLAYER_UPDATE_DYES_CONFS)" ]; then echo "FAIL no player-update-dyes confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_UPDATE_DYES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-update-dyes"
