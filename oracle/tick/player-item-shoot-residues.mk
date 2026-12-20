# Player.ItemCheck_Shoot residue arms. Included from tick.mk.
# Overlap with player-item-shoot: ItemCheck_Shoot lives in item_shoot.c.

TICK_DRIVER_LINK += sim/player/item_shoot.c sim/player/item_check.c sim/player/mount.c

PLAYER_ITEM_SHOOT_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-item-shoot-residues
PLAYER_ITEM_SHOOT_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_ITEM_SHOOT_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-shoot-residues

tick-accept-player-item-shoot-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_SHOOT_RESIDUES_CONFS)" ]; then echo "FAIL no player-item-shoot-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_SHOOT_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-shoot-residues"
