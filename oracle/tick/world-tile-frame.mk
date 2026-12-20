# Tile-frame type-B gate. Included by tick.mk.

WORLD_TILE_FRAME_CONF_DIR := $(TICK_CONF_ROOT)/world-tile-frame
WORLD_TILE_FRAME_CONFS := $(sort $(wildcard $(WORLD_TILE_FRAME_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-tile-frame

tick-accept-world-tile-frame: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_TILE_FRAME_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-tile-frame/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_TILE_FRAME_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-tile-frame"
