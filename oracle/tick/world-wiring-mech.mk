# Wiring.UpdateMech type-B gate. Included by tick.mk.

WORLD_WIRING_MECH_CONF_DIR := $(TICK_CONF_ROOT)/world-wiring-mech
WORLD_WIRING_MECH_CONFS := $(sort $(wildcard $(WORLD_WIRING_MECH_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-wiring-mech

tick-accept-world-wiring-mech: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_WIRING_MECH_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-wiring-mech/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_WIRING_MECH_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-wiring-mech"
