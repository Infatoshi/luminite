# Falling-tile type-B gate. Included by tick.mk.

WORLD_TILE_FALL_CONF_DIR := $(TICK_CONF_ROOT)/world-tile-fall
WORLD_TILE_FALL_CONFS := $(sort $(wildcard $(WORLD_TILE_FALL_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-tile-fall

tick-accept-world-tile-fall: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_TILE_FALL_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-tile-fall/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_TILE_FALL_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-tile-fall"
