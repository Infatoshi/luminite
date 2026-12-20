# Remaining NPC.FindFrame / UpdateTrails / UpdateNPC tail arms Type B gate.
# Included from tick.mk.

NPC_FRAME_TRAIL_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/npc-frame-trail-residues
NPC_FRAME_TRAIL_RESIDUES_CONFS := $(sort $(wildcard $(NPC_FRAME_TRAIL_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-frame-trail-residues

tick-accept-npc-frame-trail-residues: $(TICK_ACCEPT)
	@if [ -z "$(NPC_FRAME_TRAIL_RESIDUES_CONFS)" ]; then echo "FAIL no npc-frame-trail-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_FRAME_TRAIL_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-frame-trail-residues"
