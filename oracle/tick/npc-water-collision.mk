# NPC.UpdateNPC liquid entry and StepConveyorBelt. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_WATER_COLLISION_CONF_DIR := $(TICK_CONF_ROOT)/npc-water-collision
NPC_WATER_COLLISION_CONFS := $(sort $(wildcard $(NPC_WATER_COLLISION_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-water-collision

tick-accept-npc-water-collision: $(TICK_ACCEPT)
	@if [ -z "$(NPC_WATER_COLLISION_CONFS)" ]; then echo "FAIL no npc-water-collision confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_WATER_COLLISION_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-water-collision"
