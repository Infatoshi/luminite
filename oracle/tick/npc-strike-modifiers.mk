# NPC StrikeNPC / Projectile.Damage remaining modifier arms. Included from tick.mk.

NPC_STRIKE_MODIFIERS_CONF_DIR := $(TICK_CONF_ROOT)/npc-strike-modifiers
NPC_STRIKE_MODIFIERS_CONFS := $(sort $(wildcard $(NPC_STRIKE_MODIFIERS_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-strike-modifiers

tick-accept-npc-strike-modifiers: $(TICK_ACCEPT)
	@if [ -z "$(NPC_STRIKE_MODIFIERS_CONFS)" ]; then echo "FAIL no npc-strike-modifiers confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STRIKE_MODIFIERS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-strike-modifiers"
