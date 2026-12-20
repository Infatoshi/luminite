# Hardmode biome spread type-B gate. Included by tick.mk.

WORLD_HARDMODE_SPREAD_CONFS := $(sort $(wildcard $(TICK_CONF_ROOT)/world-hardmode-spread/*.conf))

.PHONY: tick-accept-world-hardmode-spread

tick-accept-world-hardmode-spread: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_HARDMODE_SPREAD_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-hardmode-spread/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_HARDMODE_SPREAD_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-hardmode-spread"
