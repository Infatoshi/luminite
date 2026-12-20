# Town NPC housing (StartRoomCheck / CheckRoom / RoomNeeds / ScoreRoom) type-B gate.
# Included by tick.mk.

WORLD_HOUSING_CHECK_CONF_DIR := $(TICK_CONF_ROOT)/world-housing-check
WORLD_HOUSING_CHECK_CONFS := $(sort $(wildcard $(WORLD_HOUSING_CHECK_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-housing-check

tick-accept-world-housing-check: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_HOUSING_CHECK_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-housing-check/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_HOUSING_CHECK_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-housing-check"
