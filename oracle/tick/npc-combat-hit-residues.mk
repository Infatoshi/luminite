# Remaining NPC.StrikeNPC / HitEffect / PlayerInteraction / ReflectProjectile
# and Projectile.Damage NPC-loop arms. Included from tick.mk.

NPC_COMBAT_HIT_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/npc-combat-hit-residues
NPC_COMBAT_HIT_RESIDUES_CONFS := $(sort $(wildcard $(NPC_COMBAT_HIT_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-combat-hit-residues

tick-accept-npc-combat-hit-residues: $(TICK_ACCEPT)
	@if [ -z "$(NPC_COMBAT_HIT_RESIDUES_CONFS)" ]; then echo "FAIL no npc-combat-hit-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_COMBAT_HIT_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-combat-hit-residues"
