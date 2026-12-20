# Player.ItemCheck tile/wall placement arm. Included from tick.mk.
# Overlap with player-item-consume / player-item-shoot: ItemCheck entry lives
# in item_check.c (those lanes own their copies). This lane owns item_place.c
# and PlaceThing. place_wall.c is the worldgen PlaceWall body.

TICK_DRIVER_LINK += sim/player/item_check.c sim/player/item_place.c \
	sim/worldgen/place_wall.c

PLAYER_ITEM_PLACE_CONF_DIR := $(TICK_CONF_ROOT)/player-item-place
PLAYER_ITEM_PLACE_CONFS := $(sort $(wildcard $(PLAYER_ITEM_PLACE_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-place

tick-accept-player-item-place: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_PLACE_CONFS)" ]; then echo "FAIL no player-item-place confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_PLACE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-place"
