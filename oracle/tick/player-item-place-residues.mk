# Player.PlaceThing residue arms. Included from tick.mk.
# Overlap with player-item-place: PlaceThing lives in item_place.c.

TICK_DRIVER_LINK += sim/player/item_check.c sim/player/item_place.c \
	sim/worldgen/place_wall.c

PLAYER_ITEM_PLACE_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-item-place-residues
PLAYER_ITEM_PLACE_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_ITEM_PLACE_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-place-residues

tick-accept-player-item-place-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_PLACE_RESIDUES_CONFS)" ]; then echo "FAIL no player-item-place-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_PLACE_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-place-residues"
