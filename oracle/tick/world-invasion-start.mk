# StartDay StartInvasion and UpdateInvasion end-flag type-B gate.

WORLD_INVASION_START_CONF_DIR := $(TICK_CONF_ROOT)/world-invasion-start
WORLD_INVASION_START_CONFS := $(sort $(wildcard $(WORLD_INVASION_START_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-invasion-start

tick-accept-world-invasion-start: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_INVASION_START_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-invasion-start/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_INVASION_START_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-invasion-start"
