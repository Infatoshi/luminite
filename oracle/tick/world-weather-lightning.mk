# Main.UpdateWeather remaining arms and UpdateTime travel/tax hooks.
# Included by tick.mk.

WORLD_WEATHER_LIGHTNING_CONF_DIR := $(TICK_CONF_ROOT)/world-weather-lightning
WORLD_WEATHER_LIGHTNING_CONFS := $(sort $(wildcard $(WORLD_WEATHER_LIGHTNING_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-weather-lightning

tick-accept-world-weather-lightning: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_WEATHER_LIGHTNING_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-weather-lightning/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_WEATHER_LIGHTNING_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-weather-lightning"
