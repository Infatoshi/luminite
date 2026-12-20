# WorldGen.KillTile_GetItemDrops / KillWall_GetItemDrops remaining tables.
# Included from tick.mk. Overlap: tick_worldgen.c owns KillTile/KillWall
# shells and calls tile_drops.c for the drop tables.

TICK_DRIVER_LINK += sim/world/tile_drops.c

WORLD_KILL_TILE_DROPS_CONF_DIR := $(TICK_CONF_ROOT)/world-kill-tile-drops
WORLD_KILL_TILE_DROPS_CONFS := $(sort $(wildcard $(WORLD_KILL_TILE_DROPS_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-kill-tile-drops

tick-accept-world-kill-tile-drops: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_KILL_TILE_DROPS_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-kill-tile-drops/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_KILL_TILE_DROPS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-kill-tile-drops"
