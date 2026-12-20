# Door interaction type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile. door.c is in TICK_DRIVER_SRCS.

WORLD_DOORS_CONF_DIR := $(TICK_CONF_ROOT)/world-doors
WORLD_DOORS_CONFS := $(sort $(wildcard $(WORLD_DOORS_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-doors

tick-accept-world-doors: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_DOORS_CONFS)" ]; then echo "FAIL no world-doors confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(WORLD_DOORS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-doors"
