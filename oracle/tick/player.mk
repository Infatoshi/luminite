# Full Player.Update type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile. Player sources come from player-movement.mk.

PLAYER_UPDATE_CONF_DIR := $(TICK_CONF_ROOT)/player
PLAYER_UPDATE_CONFS := $(sort $(wildcard $(PLAYER_UPDATE_CONF_DIR)/*.conf))

.PHONY: tick-accept-player

tick-accept-player: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_UPDATE_CONFS)" ]; then echo "FAIL no player confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_UPDATE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player"
