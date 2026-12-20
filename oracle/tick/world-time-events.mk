# World-time-events type-B gate. Included by tick.mk.

WORLD_TIME_EVENTS_CONF_DIR := $(TICK_CONF_ROOT)/world-time-events
WORLD_TIME_EVENTS_CONFS := $(sort $(wildcard $(WORLD_TIME_EVENTS_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-time-events

tick-accept-world-time-events: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_TIME_EVENTS_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-time-events/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_TIME_EVENTS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-time-events"
