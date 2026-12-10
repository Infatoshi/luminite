# World-pylon-moonlord type-B gate. Included by tick.mk.

WORLD_PYLON_MOONLORD_CONF_DIR := tick/confs/world-pylon-moonlord
WORLD_PYLON_MOONLORD_CONFS := $(sort $(wildcard $(WORLD_PYLON_MOONLORD_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-pylon-moonlord

tick-accept-world-pylon-moonlord: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_PYLON_MOONLORD_CONFS)" ]; then \
		echo "FAIL no tick/confs/world-pylon-moonlord/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_PYLON_MOONLORD_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-pylon-moonlord"
