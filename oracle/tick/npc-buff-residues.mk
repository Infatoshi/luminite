# NPC.AddBuff / DelBuff / BuffApplyDOTs / BuffApplyVFX residue arms.
# Included from tick.mk. Does not edit hellstone/Makefile.

NPC_BUFF_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/npc-buff-residues
NPC_BUFF_RESIDUES_CONFS := $(sort $(wildcard $(NPC_BUFF_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-buff-residues

tick-accept-npc-buff-residues: $(TICK_ACCEPT)
	@if [ -z "$(NPC_BUFF_RESIDUES_CONFS)" ]; then echo "FAIL no npc-buff-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_BUFF_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-buff-residues"
