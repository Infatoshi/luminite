# Main.UpdateTime_StartNight spawnEye / spawnHardBoss / Deerclops type-B gate.
# Included by tick.mk.

WORLD_BOSS_NIGHT_SPAWN_CONF_DIR := $(TICK_CONF_ROOT)/world-boss-night-spawn
WORLD_BOSS_NIGHT_SPAWN_CONFS := $(sort $(wildcard $(WORLD_BOSS_NIGHT_SPAWN_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-boss-night-spawn

tick-accept-world-boss-night-spawn: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_BOSS_NIGHT_SPAWN_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-boss-night-spawn/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_BOSS_NIGHT_SPAWN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-boss-night-spawn"
