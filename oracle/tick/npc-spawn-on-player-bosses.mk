# NPC.SpawnOnPlayer late bosses (Plantera 262, Golem 245, Duke Fishron 370).
# spawn_boss.c is already in NPC_TICK_SRCS. Call sites: fishing.c PullBobber,
# item_check_boss.c Lihzahrd altar, tick_worldgen.c CheckJunglePlant type 238.
# Overlap: npc-spawn-boss owns spawn_boss.c early types; case 398 stays
# fail-closed for the pylon lane.

TICK_DRIVER_LINK += sim/player/item_check_boss.c sim/player/fishing.c

NPC_SPAWN_ON_PLAYER_BOSSES_CONF_DIR := $(TICK_CONF_ROOT)/npc-spawn-on-player-bosses
NPC_SPAWN_ON_PLAYER_BOSSES_CONFS := $(sort $(wildcard $(NPC_SPAWN_ON_PLAYER_BOSSES_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-spawn-on-player-bosses

tick-accept-npc-spawn-on-player-bosses: $(TICK_ACCEPT)
	@if [ -z "$(NPC_SPAWN_ON_PLAYER_BOSSES_CONFS)" ]; then echo "FAIL no npc-spawn-on-player-bosses confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_SPAWN_ON_PLAYER_BOSSES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-spawn-on-player-bosses"
