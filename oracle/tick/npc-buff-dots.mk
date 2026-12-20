# NPC.UpdateNPC_BuffApplyDOTs type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_BUFF_DOTS_CONF_DIR := $(TICK_CONF_ROOT)/npc-buff-dots
NPC_BUFF_DOTS_CONFS := $(sort $(wildcard $(NPC_BUFF_DOTS_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-buff-dots

tick-accept-npc-buff-dots: $(TICK_ACCEPT)
	@if [ -z "$(NPC_BUFF_DOTS_CONFS)" ]; then echo "FAIL no npc-buff-dots confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_BUFF_DOTS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-buff-dots"
