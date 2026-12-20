# Random tile tick (grass, vine, sapling, plant) type-B gate. Included by tick.mk.

WORLD_TILE_GROWTH_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/world-tile-growth)
WORLD_TILE_GROWTH_CONFS := $(sort $(wildcard $(WORLD_TILE_GROWTH_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-tile-growth

tick-accept-world-tile-growth: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_TILE_GROWTH_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-tile-growth/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_TILE_GROWTH_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-tile-growth"
