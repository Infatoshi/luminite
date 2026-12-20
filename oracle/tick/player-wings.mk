# Player.Update wing flight block. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/wings.c

PLAYER_WINGS_CONF_DIR := $(TICK_CONF_ROOT)/player-wings
PLAYER_WINGS_CONFS := $(sort $(wildcard $(PLAYER_WINGS_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-wings

tick-accept-player-wings: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_WINGS_CONFS)" ]; then echo "FAIL no player-wings confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_WINGS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-wings"
