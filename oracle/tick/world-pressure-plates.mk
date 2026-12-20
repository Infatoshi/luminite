# Collision.SwitchTiles pressure-plate type-B gate. Included by tick.mk.

TICK_DRIVER_LINK += sim/world/pressure_plate.c

WORLD_PRESSURE_PLATES_CONF_DIR := $(TICK_CONF_ROOT)/world-pressure-plates
WORLD_PRESSURE_PLATES_CONFS := $(sort $(wildcard $(WORLD_PRESSURE_PLATES_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-pressure-plates

tick-accept-world-pressure-plates: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_PRESSURE_PLATES_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-pressure-plates/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_PRESSURE_PLATES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-pressure-plates"
