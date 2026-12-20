# Chest interaction type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile. chest.c is appended to TICK_DRIVER_LINK.

TICK_DRIVER_LINK += sim/player/chest.c

PLAYER_CHEST_OPEN_CONF_DIR := $(TICK_CONF_ROOT)/player-chest-open
PLAYER_CHEST_OPEN_CONFS := $(sort $(wildcard $(PLAYER_CHEST_OPEN_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-chest-open

tick-accept-player-chest-open: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_CHEST_OPEN_CONFS)" ]; then echo "FAIL no player-chest-open confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_CHEST_OPEN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-chest-open"
