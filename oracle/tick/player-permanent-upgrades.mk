# Player.ItemCheck Life Crystal / Mana Crystal / Life Fruit.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/upgrades.c

PLAYER_PERMANENT_UPGRADES_CONF_DIR := $(TICK_CONF_ROOT)/player-permanent-upgrades
PLAYER_PERMANENT_UPGRADES_CONFS := $(sort $(wildcard $(PLAYER_PERMANENT_UPGRADES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-permanent-upgrades

tick-accept-player-permanent-upgrades: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_PERMANENT_UPGRADES_CONFS)" ]; then echo "FAIL no player-permanent-upgrades confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_PERMANENT_UPGRADES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-permanent-upgrades"
