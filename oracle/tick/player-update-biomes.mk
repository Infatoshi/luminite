# Player.UpdateBiomes type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/biomes.c

PLAYER_UPDATE_BIOMES_CONF_DIR := $(TICK_CONF_ROOT)/player-update-biomes
PLAYER_UPDATE_BIOMES_CONFS := $(sort $(wildcard $(PLAYER_UPDATE_BIOMES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-update-biomes

tick-accept-player-update-biomes: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_UPDATE_BIOMES_CONFS)" ]; then \
		echo "FAIL no player-update-biomes confs"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(PLAYER_UPDATE_BIOMES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-update-biomes"
