# Bed spawn type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile. bed_spawn.c is appended to TICK_DRIVER_LINK.

TICK_DRIVER_LINK += sim/player/bed_spawn.c

PLAYER_BED_SPAWN_CONF_DIR := $(TICK_CONF_ROOT)/player-bed-spawn
PLAYER_BED_SPAWN_CONFS := $(sort $(wildcard $(PLAYER_BED_SPAWN_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-bed-spawn

tick-accept-player-bed-spawn: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_BED_SPAWN_CONFS)" ]; then echo "FAIL no player-bed-spawn confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_BED_SPAWN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-bed-spawn"
