# Player.ItemCheck melee swing (useStyle 1). Included from tick.mk.

TICK_DRIVER_LINK += sim/player/item_check.c sim/npc/combat.c sim/player/attack_speed.c sim/player/defense.c

PLAYER_ITEM_SWING_CONF_DIR := $(TICK_CONF_ROOT)/player-item-swing
PLAYER_ITEM_SWING_CONFS := $(sort $(wildcard $(PLAYER_ITEM_SWING_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-swing

tick-accept-player-item-swing: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_SWING_CONFS)" ]; then echo "FAIL no player-item-swing confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_SWING_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-swing"
