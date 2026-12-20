# Active Goblin Army type-B gate. Included from tick.mk.

WORLD_INVASION_ACTIVE_CONF_DIR := $(TICK_CONF_ROOT)/world-invasion-active
WORLD_INVASION_ACTIVE_CONFS := $(sort $(wildcard $(WORLD_INVASION_ACTIVE_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-invasion-active

tick-accept-world-invasion-active: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_INVASION_ACTIVE_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-invasion-active/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_INVASION_ACTIVE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-invasion-active"
