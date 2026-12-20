# NPC.SpawnOnPlayer / SpawnBoss type-B gate. Included from tick.mk.
# ItemCheck summon arm lives in sim/player/item_check_boss.c (overlap with
# player-item-swing item_check.c and player-item-consume item_consume.c).

TICK_DRIVER_LINK += sim/player/item_check_boss.c

NPC_SPAWN_BOSS_CONF_DIR := $(TICK_CONF_ROOT)/npc-spawn-boss
NPC_SPAWN_BOSS_CONFS := $(sort $(wildcard $(NPC_SPAWN_BOSS_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-spawn-boss

tick-accept-npc-spawn-boss: $(TICK_ACCEPT)
	@if [ -z "$(NPC_SPAWN_BOSS_CONFS)" ]; then echo "FAIL no npc-spawn-boss confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_SPAWN_BOSS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-spawn-boss"
