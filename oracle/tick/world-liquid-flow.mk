# World liquid-flow type-B gate. Included by tick.mk.
# Liquid.UpdateLiquid / Update / AddWater / DelWater / LiquidCheck.

WORLD_LIQUID_FLOW_CONFS := $(sort $(wildcard $(TICK_CONF_ROOT)/world-liquid-flow/*.conf))

.PHONY: tick-accept-world-liquid-flow

tick-accept-world-liquid-flow: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_LIQUID_FLOW_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-liquid-flow/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_LIQUID_FLOW_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-liquid-flow"
