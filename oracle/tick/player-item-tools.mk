# Player.ItemCheck mining tools (pickaxe/axe/hammer). Included from tick.mk.
# Overlap: item_check.c is the player-item-swing ItemCheck shell; combat.c is
# the melee StrikeNPC helper that shell calls after a tool swing.

TICK_DRIVER_LINK += sim/player/item_check.c sim/player/item_tools.c \
	sim/npc/combat.c

PLAYER_ITEM_TOOLS_CONF_DIR := $(TICK_CONF_ROOT)/player-item-tools
PLAYER_ITEM_TOOLS_CONFS := $(sort $(wildcard $(PLAYER_ITEM_TOOLS_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-tools

tick-accept-player-item-tools: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_TOOLS_CONFS)" ]; then echo "FAIL no player-item-tools confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_TOOLS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-tools"
