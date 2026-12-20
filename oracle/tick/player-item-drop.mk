# Player item drop type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/item_drop.c

PLAYER_ITEM_DROP_CONF_DIR := $(TICK_CONF_ROOT)/player-item-drop
PLAYER_ITEM_DROP_CONFS := $(sort $(wildcard $(PLAYER_ITEM_DROP_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-drop

tick-accept-player-item-drop: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_DROP_CONFS)" ]; then echo "FAIL no player-item-drop confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_DROP_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-drop"
