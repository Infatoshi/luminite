# Shadow orb / crimson heart smash type-B gate. Included from tick.mk.
# Overlap: item_check.c / item_tools.c are the player-item-tools ItemCheck
# shell and mining arm (this lane adds the type-31 hammer path).
# spawn_boss.c / combat.c overlap npc-spawn-boss and npc-combat-strike.

TICK_DRIVER_LINK += sim/player/item_check.c sim/player/item_tools.c \
	sim/npc/combat.c sim/npc/spawn_boss.c sim/world/orb_smash.c

WORLD_ORB_SMASH_CONF_DIR := $(TICK_CONF_ROOT)/world-orb-smash
WORLD_ORB_SMASH_CONFS := $(sort $(wildcard $(WORLD_ORB_SMASH_CONF_DIR)/*.conf))

.PHONY: tick-accept-world-orb-smash

tick-accept-world-orb-smash: $(TICK_ACCEPT)
	@if [ -z "$(WORLD_ORB_SMASH_CONFS)" ]; then echo "FAIL no world-orb-smash confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(WORLD_ORB_SMASH_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-orb-smash"
