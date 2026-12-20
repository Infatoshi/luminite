# Remaining NPC.checkDead / NPCLoot / drop-rule / moon / banner arms.
# Included from tick.mk. Does not edit hellstone/Makefile.

NPC_DEATH_LOOT_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/npc-death-loot-residues
NPC_DEATH_LOOT_RESIDUES_CONFS := $(sort $(wildcard $(NPC_DEATH_LOOT_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-death-loot-residues

tick-accept-npc-death-loot-residues: $(TICK_ACCEPT)
	@if [ -z "$(NPC_DEATH_LOOT_RESIDUES_CONFS)" ]; then echo "FAIL no npc-death-loot-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_DEATH_LOOT_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-death-loot-residues"
