# Player.DashMovement and Player.Update double-tap timers.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/dash.c

PLAYER_DASH_CONF_DIR := $(TICK_CONF_ROOT)/player-dash
PLAYER_DASH_CONFS := $(sort $(wildcard $(PLAYER_DASH_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-dash

tick-accept-player-dash: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_DASH_CONFS)" ]; then echo "FAIL no player-dash confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_DASH_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-dash"
