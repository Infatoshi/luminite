# Main.HandleMeteorFall / WorldGen.dropMeteor / WorldGen.meteor type-B gate.

WORLD_METEOR_DROP_CONF_DIR := $(TICK_CONF_ROOT)/world-meteor-drop
WORLD_METEOR_DROP_CONFS := $(sort $(wildcard $(WORLD_METEOR_DROP_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-meteor-drop

tick-accept-world-meteor-drop: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_METEOR_DROP_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-meteor-drop/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_METEOR_DROP_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-meteor-drop"
