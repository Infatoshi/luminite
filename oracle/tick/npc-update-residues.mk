# NPC.UpdateNPC remaining shell arms Type B gate. Included from tick.mk.

NPC_UPDATE_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/npc-update-residues
NPC_UPDATE_RESIDUES_CONFS := $(sort $(wildcard $(NPC_UPDATE_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-update-residues

tick-accept-npc-update-residues: $(TICK_ACCEPT)
	@if [ -z "$(NPC_UPDATE_RESIDUES_CONFS)" ]; then echo "FAIL no npc-update-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_UPDATE_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-update-residues"
