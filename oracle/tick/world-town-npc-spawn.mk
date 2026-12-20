# Town NPC arrival (SpawnTownNPC / StartRoomCheck) type-B gate.
# Included by tick.mk.

WORLD_TOWN_NPC_SPAWN_CONF_DIR := $(TICK_CONF_ROOT)/world-town-npc-spawn
WORLD_TOWN_NPC_SPAWN_CONFS := $(sort $(wildcard $(WORLD_TOWN_NPC_SPAWN_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-town-npc-spawn

tick-accept-world-town-npc-spawn: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_TOWN_NPC_SPAWN_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-town-npc-spawn/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(WORLD_TOWN_NPC_SPAWN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-town-npc-spawn"
