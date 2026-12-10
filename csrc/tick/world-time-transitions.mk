# Main.UpdateTime dusk/dawn/rain/wind type-B gate. Included by tick.mk.

WORLD_TIME_TRANSITIONS_CONF_DIR := tick/confs/world-time-transitions
WORLD_TIME_TRANSITIONS_CONFS := $(sort $(wildcard $(WORLD_TIME_TRANSITIONS_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-time-transitions

tick-accept-world-time-transitions: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_TIME_TRANSITIONS_CONFS)" ]; then \
		echo "FAIL no tick/confs/world-time-transitions/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_TIME_TRANSITIONS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-time-transitions"
