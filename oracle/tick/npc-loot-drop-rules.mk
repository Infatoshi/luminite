# NPC loot drop rules type B gate. Included from tick.mk.

NPC_LOOT_DROP_RULES_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/npc-loot-drop-rules)
NPC_LOOT_DROP_RULES_CONFS := $(sort $(wildcard $(NPC_LOOT_DROP_RULES_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-loot-drop-rules

tick-accept-npc-loot-drop-rules: $(TICK_ACCEPT)
	@if [ -z "$(NPC_LOOT_DROP_RULES_CONFS)" ]; then echo "FAIL no npc-loot-drop-rules confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_LOOT_DROP_RULES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-loot-drop-rules"
