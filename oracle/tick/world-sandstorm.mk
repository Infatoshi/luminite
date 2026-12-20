# Sandstorm / blizzard type-B gate. Included by tick.mk.

WORLD_SANDSTORM_CONF_DIR := $(TICK_CONF_ROOT)/world-sandstorm
WORLD_SANDSTORM_CONFS := $(sort $(wildcard $(WORLD_SANDSTORM_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-sandstorm

tick-accept-world-sandstorm: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_SANDSTORM_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-sandstorm/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_SANDSTORM_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-sandstorm"
