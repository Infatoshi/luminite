# Player.UpdateTeleportVisuals type-B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/teleport_visuals.c

PLAYER_TELEPORT_VISUALS_CONF_DIR := $(TICK_CONF_ROOT)/player-teleport-visuals
PLAYER_TELEPORT_VISUALS_CONFS := $(sort $(wildcard $(PLAYER_TELEPORT_VISUALS_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-teleport-visuals

tick-accept-player-teleport-visuals: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_TELEPORT_VISUALS_CONFS)" ]; then echo "FAIL no player-teleport-visuals confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_TELEPORT_VISUALS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-teleport-visuals"
