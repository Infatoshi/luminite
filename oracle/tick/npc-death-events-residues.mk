# Remaining NPC.DoDeathEvents / NPCLoot residue arms type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

NPC_DEATH_EVENTS_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/npc-death-events-residues
NPC_DEATH_EVENTS_RESIDUES_CONFS := $(sort $(wildcard $(NPC_DEATH_EVENTS_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-death-events-residues

tick-accept-npc-death-events-residues: $(TICK_ACCEPT)
	@if [ -z "$(NPC_DEATH_EVENTS_RESIDUES_CONFS)" ]; then echo "FAIL no npc-death-events-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_DEATH_EVENTS_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-death-events-residues"
